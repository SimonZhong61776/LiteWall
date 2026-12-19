#include "pch.h"
#include "app.h"

#include "messages.h"
#include "resource.h"
#include "util.h"

#include <cstring>

namespace lw {
namespace {

constexpr UINT kTrayOpen = 41001;
constexpr UINT kTrayPause = 41002;
constexpr UINT kTrayChoose = 41003;
constexpr UINT kTrayExit = 41004;
constexpr UINT kTrayStatus = 41005;

}  // namespace

App::App(HINSTANCE instance, std::wstring startupVideo, bool startHidden)
    : instance_(instance), startupVideo_(std::move(startupVideo)), startHidden_(startHidden) {}

App::~App() {
    if (!exiting_) RequestExit();
    if (iconSmall_) DestroyIcon(iconSmall_);
    if (iconBig_) DestroyIcon(iconBig_);
}

bool App::CreateHostWindow() {
    iconSmall_ = static_cast<HICON>(LoadImageW(instance_, MAKEINTRESOURCEW(IDI_APP), IMAGE_ICON,
                                                GetSystemMetrics(SM_CXSMICON), GetSystemMetrics(SM_CYSMICON), LR_DEFAULTCOLOR));
    iconBig_ = static_cast<HICON>(LoadImageW(instance_, MAKEINTRESOURCEW(IDI_APP), IMAGE_ICON,
                                              GetSystemMetrics(SM_CXICON), GetSystemMetrics(SM_CYICON), LR_DEFAULTCOLOR));
    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = HostWindowProc;
    wc.hInstance = instance_;
    wc.hIcon = iconBig_;
    wc.hIconSm = iconSmall_;
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.lpszClassName = L"LiteWall.Host";
    const ATOM atom = RegisterClassExW(&wc);
    if (!atom && GetLastError() != ERROR_CLASS_ALREADY_EXISTS) {
        LogLine(L"App: RegisterClassEx(Host) failed err=%lu", GetLastError());
        return false;
    }
    host_ = CreateWindowExW(0, L"LiteWall.Host", L"LiteWall", WS_OVERLAPPED, 0, 0, 0, 0,
                            nullptr, nullptr, instance_, this);
    if (!host_) {
        LogLine(L"App: CreateWindowEx(Host) failed err=%lu", GetLastError());
        return false;
    }
    return true;
}

bool App::Initialize() {
    dataDir_ = GetDataDir();
    configPath_ = JoinPath(dataDir_, L"settings.ini");
    if (!LoadConfig(configPath_, &config_)) {
        LogLine(L"App: could not read config %ls, using defaults", configPath_.c_str());
    }
    config_ = SanitizeConfig(config_);

    if (!CreateHostWindow()) return false;
    taskbarCreatedMessage_ = RegisterWindowMessageW(L"TaskbarCreated");
    AddTrayIcon();

    displayNotify_ = RegisterPowerSettingNotification(host_, &GUID_CONSOLE_DISPLAY_STATE, DEVICE_NOTIFY_WINDOW_HANDLE);
    sessionNotify_ = WTSRegisterSessionNotification(host_, NOTIFY_FOR_THIS_SESSION) != FALSE;
    autoStartSyncFailed_ = !SyncAutoStart(config_.autoStart);
    if (autoStartSyncFailed_) LogLine(L"App: startup registry sync failed");

    engine_ = std::make_unique<WallpaperEngine>(instance_, host_);
    std::wstring engineError;
    const bool engineReady = engine_->Initialize(&engineError);
    if (!engineReady) LogLine(L"App: engine initialization failed: %ls", engineError.c_str());

    settingsWindow_ = std::make_unique<SettingsWindow>(this);
    settingsWindow_->Register(instance_);
    initialized_ = true;

    if (engineReady) {
        // A visible manual launch is an explicit request to see the wallpaper, so let it play
        // even when the laptop is running on battery. Silent --autostart keeps the power policy.
        if (!startHidden_) engine_->SetBatteryOverride(true);
        if (!startupVideo_.empty()) {
            SetVideoFile(NormalizePath(startupVideo_), !startHidden_, true);
        } else if (!config_.videoPath.empty()) {
            SetVideoFile(config_.videoPath, false, false);
        }
    }
    SetTimer(host_, TIMER_MONITOR, 800, nullptr);
    UpdateUi();
    if (!startHidden_) ShowSettings();
    LogLine(L"App: ready dataDir=%ls config=%ls startHidden=%d engineReady=%d", dataDir_.c_str(), configPath_.c_str(), startHidden_ ? 1 : 0, engineReady ? 1 : 0);
    return true;
}

int App::Run() {
    MSG msg{};
    while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    return static_cast<int>(msg.wParam);
}

void App::PersistConfig() {
    if (!SaveConfig(configPath_, config_)) {
        LogLine(L"App: SaveConfig failed %ls", configPath_.c_str());
    }
}

std::wstring App::PreviewVideoPath() const {
    if (engine_) {
        const EngineStatus& status = engine_->Status();
        if (status.hasVideo && !status.path.empty()) return status.path;
    }
    if (!lastAttemptedPath_.empty()) return lastAttemptedPath_;
    return config_.videoPath;
}

void App::ShowSettings() {
    if (!settingsWindow_) return;
    settingsWindow_->Show();
    if (HWND hwnd = settingsWindow_->Hwnd(); hwnd && IsWindow(hwnd)) {
        // Another running app can own the foreground lock when activation comes from a second
        // instance or the tray. A momentary topmost flip makes the panel visible above it.
        SetWindowPos(hwnd, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_SHOWWINDOW);
        SetWindowPos(hwnd, HWND_NOTOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_SHOWWINDOW);
        BringWindowToTop(hwnd);
        SetForegroundWindow(hwnd);
    }
    UpdateUi();
}

void App::AddTrayIcon() {
    if (!host_) return;
    if (tray_.cbSize == sizeof(tray_)) Shell_NotifyIconW(NIM_DELETE, &tray_);
    std::memset(&tray_, 0, sizeof(tray_));
    tray_.cbSize = sizeof(tray_);
    tray_.hWnd = host_;
    tray_.uID = 1;
    tray_.uFlags = NIF_MESSAGE | NIF_ICON | NIF_TIP;
    tray_.uCallbackMessage = WM_APP_TRAY;
    tray_.hIcon = iconSmall_ ? iconSmall_ : LoadIconW(nullptr, IDI_APPLICATION);
    lstrcpynW(tray_.szTip, L"轻幕 LiteWall", static_cast<int>(std::size(tray_.szTip)));
    trayAdded_ = Shell_NotifyIconW(NIM_ADD, &tray_) != FALSE;
    if (!trayAdded_) LogLine(L"App: Shell_NotifyIcon(NIM_ADD) failed err=%lu", GetLastError());
}

void App::RemoveTrayIcon() {
    if (trayAdded_) {
        Shell_NotifyIconW(NIM_DELETE, &tray_);
        trayAdded_ = false;
    }
}

void App::UpdateTray() {
    if (!trayAdded_ || !engine_) return;
    const EngineStatus& status = engine_->Status();
    std::wstring tip = L"轻幕 · " + StatusHeadline(status);
    if (status.hasVideo && !status.error && status.shouldPlay) {
        tip += L"（" + std::to_wstring(config_.fpsCap) + L" FPS 上限）";
    }
    lstrcpynW(tray_.szTip, tip.c_str(), static_cast<int>(std::size(tray_.szTip)));
    tray_.uFlags = NIF_TIP;
    Shell_NotifyIconW(NIM_MODIFY, &tray_);
}

void App::UpdateUi() {
    UpdateTray();
    if (settingsWindow_) settingsWindow_->OnStateChanged();
}

void App::SetVideoFile(const std::wstring& path, bool showError, bool saveOnSuccess) {
    if (!engine_ || !initialized_) return;
    const std::wstring normalized = NormalizePath(path);
    lastAttemptedPath_ = normalized;
    std::wstring error;
    if (engine_->SetVideo(normalized, config_, &error)) {
        config_.videoPath = normalized;
        if (saveOnSuccess) engine_->SetBatteryOverride(true);
        if (saveOnSuccess) PersistConfig();
        if (settingsWindow_) settingsWindow_->OnVideoChanged();
        LogLine(L"App: video set %ls", normalized.c_str());
    } else {
        LogLine(L"App: video open failed: %ls", error.c_str());
        if (showError) {
            std::wstring text = error.empty() ? L"视频打开失败，请尝试其他文件。" : error;
            if (text.size() > 900) text.resize(900);
            MessageBoxW(settingsWindow_ ? settingsWindow_->Hwnd() : nullptr, text.c_str(),
                        L"轻幕 · 未能打开视频", MB_OK | MB_ICONWARNING);
        }
    }
    UpdateUi();
}

void App::ChooseVideo() {
    static const wchar_t kFilter[] =
        L"常见视频 (*.mp4;*.mov;*.m4v;*.wmv;*.avi;*.mkv;*.webm;*.mpg;*.mpeg;*.m2ts;*.ts;*.3gp)\0"
        L"*.mp4;*.mov;*.m4v;*.wmv;*.avi;*.mkv;*.webm;*.mpg;*.mpeg;*.m2ts;*.ts;*.3gp\0"
        L"所有文件 (*.*)\0*.*\0\0";
    std::wstring initialDir;
    const std::wstring current = PreviewVideoPath();
    if (!current.empty()) initialDir = DirectoryName(current);
    std::vector<wchar_t> fileBuffer(32768, L'\0');
    OPENFILENAMEW ofn{};
    ofn.lStructSize = sizeof(ofn);
    ofn.hwndOwner = settingsWindow_ && settingsWindow_->Hwnd() ? settingsWindow_->Hwnd() : host_;
    ofn.lpstrFilter = kFilter;
    ofn.nFilterIndex = 1;
    ofn.lpstrFile = fileBuffer.data();
    ofn.nMaxFile = static_cast<DWORD>(fileBuffer.size());
    ofn.lpstrInitialDir = initialDir.empty() ? nullptr : initialDir.c_str();
    ofn.lpstrTitle = L"选择动态壁纸视频";
    ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_EXPLORER | OFN_NOCHANGEDIR;
    ofn.lpstrDefExt = L"mp4";
    if (GetOpenFileNameW(&ofn)) {
        SetVideoFile(fileBuffer.data(), true, true);
    }
}

void App::TogglePause() {
    if (!engine_) return;
    const EngineStatus status = engine_->Status();
    if (!status.hasVideo) return;
    if (status.shouldPlay) {
        engine_->SetUserPaused(true);
    } else {
        // "Continue" must resume the actual playback state, not blindly toggle userPaused.
        // It is also an explicit override of the battery / battery-saver auto-pause policy.
        engine_->SetUserPaused(false);
        const EngineStatus after = engine_->Status();
        if (!after.shouldPlay && (after.reason == PauseReason::Battery || after.reason == PauseReason::BatterySaver)) {
            engine_->SetBatteryOverride(true);
        }
    }
    UpdateUi();
}

void App::RestoreDesktop() {
    if (!engine_) return;
    engine_->ClearVideo();
    config_.videoPath.clear();
    lastAttemptedPath_.clear();
    PersistConfig();
    if (settingsWindow_) settingsWindow_->OnVideoChanged();
    UpdateUi();
}

void App::TogglePauseOnBattery() {
    config_.pauseOnBattery = !config_.pauseOnBattery;
    PersistConfig();
    if (config_.pauseOnBattery && engine_) engine_->SetBatteryOverride(false);
    if (engine_) engine_->ApplyConfig(config_);
    UpdateUi();
}

void App::TogglePauseWhenOccluded() {
    config_.pauseWhenOccluded = !config_.pauseWhenOccluded;
    PersistConfig();
    if (engine_) engine_->ApplyConfig(config_);
    UpdateUi();
}

void App::SetFpsCap(int fps) {
    if (!IsAllowedFps(fps) || config_.fpsCap == fps) return;
    config_.fpsCap = fps;
    PersistConfig();
    if (engine_) engine_->ApplyConfig(config_);
    UpdateUi();
}

void App::SetFitMode(FitMode mode) {
    if (config_.fitMode == mode) return;
    config_.fitMode = mode;
    PersistConfig();
    if (engine_) engine_->ApplyConfig(config_);
    UpdateUi();
}

bool App::SyncAutoStart(bool enabled) {
    HKEY key = nullptr;
    const LONG open = RegCreateKeyExW(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\Run",
                                      0, nullptr, 0, KEY_SET_VALUE, nullptr, &key, nullptr);
    if (open != ERROR_SUCCESS) return false;
    LONG result = ERROR_SUCCESS;
    if (enabled) {
        const std::wstring command = L"\"" + GetExecutablePath() + L"\" --autostart";
        result = RegSetValueExW(key, L"LiteWall", 0, REG_SZ,
                                reinterpret_cast<const BYTE*>(command.c_str()),
                                static_cast<DWORD>((command.size() + 1) * sizeof(wchar_t)));
    } else {
        result = RegDeleteValueW(key, L"LiteWall");
        if (result == ERROR_FILE_NOT_FOUND) result = ERROR_SUCCESS;
    }
    RegCloseKey(key);
    return result == ERROR_SUCCESS;
}

void App::ToggleAutoStart() {
    const bool next = !config_.autoStart;
    if (!SyncAutoStart(next)) {
        MessageBoxW(settingsWindow_ ? settingsWindow_->Hwnd() : nullptr,
                    L"写入开机启动项失败，请检查当前用户权限后重试。", L"轻幕", MB_OK | MB_ICONWARNING);
        return;
    }
    config_.autoStart = next;
    PersistConfig();
    UpdateUi();
}

void App::HandleTrayCommand(UINT command) {
    switch (command) {
        case kTrayOpen: ShowSettings(); break;
        case kTrayPause: TogglePause(); break;
        case kTrayChoose: ChooseVideo(); break;
        case kTrayExit: RequestExit(); break;
        default: break;
    }
}

void App::ShowTrayMenu() {
    if (!host_ || !engine_) return;
    const EngineStatus& status = engine_->Status();
    HMENU menu = CreatePopupMenu();
    if (!menu) return;
    AppendMenuW(menu, MF_STRING, kTrayOpen, L"打开轻幕");
    AppendMenuW(menu, MF_STRING | (status.hasVideo ? 0U : MF_GRAYED), kTrayPause,
                status.shouldPlay ? L"暂停播放" : L"继续播放");
    AppendMenuW(menu, MF_STRING, kTrayChoose, L"更换视频…");
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    const std::wstring line = L"状态：" + StatusHeadline(status);
    AppendMenuW(menu, MF_STRING | MF_DISABLED | MF_GRAYED, kTrayStatus, line.c_str());
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(menu, MF_STRING, kTrayExit, L"退出轻幕");
    POINT pt{};
    GetCursorPos(&pt);
    SetForegroundWindow(host_);
    const UINT command = TrackPopupMenuEx(menu, TPM_RIGHTBUTTON | TPM_RETURNCMD | TPM_NONOTIFY, pt.x, pt.y, host_, nullptr);
    DestroyMenu(menu);
    PostMessageW(host_, WM_NULL, 0, 0);
    if (command) HandleTrayCommand(command);
}

void App::OnTrayMessage(WPARAM /*wParam*/, LPARAM lParam) {
    switch (lParam) {
        case WM_RBUTTONUP:
        case WM_CONTEXTMENU:
            ShowTrayMenu();
            break;
        case WM_LBUTTONUP:
        case WM_LBUTTONDBLCLK:
            ShowSettings();
            break;
        default:
            break;
    }
}

void App::HandleCopyData(const COPYDATASTRUCT* data) {
    if (!data || data->dwData != COPYDATA_SET_VIDEO || !data->lpData || data->cbData < sizeof(wchar_t)) return;
    const size_t chars = data->cbData / sizeof(wchar_t);
    std::wstring path(static_cast<const wchar_t*>(data->lpData), chars);
    const size_t nul = path.find(L'\0');
    if (nul != std::wstring::npos) path.resize(nul);
    if (!path.empty()) SetVideoFile(path, true, true);
    ShowSettings();
}

LRESULT CALLBACK App::HostWindowProc(HWND hwnd, UINT message, WPARAM wParam, LPARAM lParam) {
    App* self = reinterpret_cast<App*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    if (message == WM_NCCREATE) {
        auto* cs = reinterpret_cast<CREATESTRUCTW*>(lParam);
        self = static_cast<App*>(cs->lpCreateParams);
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
        if (self) self->host_ = hwnd;
    }
    if (!self) return DefWindowProcW(hwnd, message, wParam, lParam);
    return self->HandleHostMessage(message, wParam, lParam);
}

LRESULT App::HandleHostMessage(UINT message, WPARAM wParam, LPARAM lParam) {
    if (taskbarCreatedMessage_ != 0 && message == taskbarCreatedMessage_) {
        LogLine(L"App: TaskbarCreated");
        trayAdded_ = false;
        AddTrayIcon();
        if (engine_) engine_->OnTaskbarCreated();
        UpdateUi();
        return 0;
    }
    switch (message) {
        case WM_TIMER:
            if (wParam == TIMER_MONITOR && engine_ && initialized_) engine_->OnTimer();
            return 0;
        case WM_APP_PLAYER_EVENT:
            if (engine_) engine_->OnPlayerEvent(reinterpret_cast<PlayerEvent*>(lParam));
            else delete reinterpret_cast<PlayerEvent*>(lParam);
            return 0;
        case WM_APP_FRAME_DUE:
            if (engine_) engine_->OnFrameDue(static_cast<UINT64>(wParam));
            return 0;
        case WM_APP_ENGINE_CHANGED:
            UpdateUi();
            return 0;
        case WM_APP_SHOW_SETTINGS:
            if (wParam != 0 && engine_) engine_->SetBatteryOverride(true);
            ShowSettings();
            return 0;
        case WM_APP_TRAY:
            OnTrayMessage(wParam, lParam);
            return 0;
        case WM_COPYDATA:
            HandleCopyData(reinterpret_cast<const COPYDATASTRUCT*>(lParam));
            return TRUE;
        case WM_DISPLAYCHANGE:
            if (engine_ && initialized_) engine_->OnDisplayChange();
            return 0;
        case WM_POWERBROADCAST:
            if (engine_ && initialized_) {
                switch (wParam) {
                    case PBT_APMSUSPEND:
                        engine_->OnSuspend(true);
                        break;
                    case PBT_APMRESUMEAUTOMATIC:
                    case PBT_APMRESUMESUSPEND:
                    case PBT_APMRESUMECRITICAL:
                        engine_->OnSuspend(false);
                        break;
                    case PBT_APMPOWERSTATUSCHANGE:
                        engine_->OnPowerStatusChanged();
                        break;
                    case PBT_POWERSETTINGCHANGE:
                        engine_->OnPowerSetting(reinterpret_cast<const POWERBROADCAST_SETTING*>(lParam));
                        break;
                    default:
                        break;
                }
            }
            return TRUE;
        case WM_WTSSESSION_CHANGE:
            if (engine_ && initialized_) engine_->OnSessionChange(wParam);
            return 0;
        case WM_QUERYENDSESSION:
            return TRUE;
        case WM_ENDSESSION:
            if (wParam && engine_) engine_->Shutdown();
            return 0;
        case WM_CLOSE:
            RequestExit();
            return 0;
        case WM_DESTROY:
            if (host_) KillTimer(host_, TIMER_MONITOR);
            PostQuitMessage(0);
            return 0;
        default:
            break;
    }
    return DefWindowProcW(host_, message, wParam, lParam);
}

void App::RequestExit() {
    if (exiting_) return;
    exiting_ = true;
    if (host_) KillTimer(host_, TIMER_MONITOR);
    if (settingsWindow_) settingsWindow_->Destroy();
    ShutdownGdiplusRuntime();
    if (engine_) engine_->Shutdown();
    RemoveTrayIcon();
    if (displayNotify_) {
        UnregisterPowerSettingNotification(displayNotify_);
        displayNotify_ = nullptr;
    }
    if (sessionNotify_ && host_) {
        WTSUnRegisterSessionNotification(host_);
        sessionNotify_ = false;
    }
    if (host_ && IsWindow(host_)) {
        DestroyWindow(host_);
        host_ = nullptr;
    }
}

}  // namespace lw
