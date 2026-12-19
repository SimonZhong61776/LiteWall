#include "pch.h"
#include "wallpaper_engine.h"
#include "messages.h"
#include "util.h"

#include <cstring>

namespace lw {
namespace {

std::wstring StatusKey(const EngineStatus& s) {
    std::wstring key;
    key.reserve(128);
    key += s.initialized ? L'1' : L'0';
    key += s.hasVideo ? L'1' : L'0';
    key += s.hasSurface ? L'1' : L'0';
    key += s.shouldPlay ? L'1' : L'0';
    key += s.error ? L'1' : L'0';
    key += s.userPaused ? L'1' : L'0';
    key += static_cast<wchar_t>(L'a' + static_cast<int>(s.reason));
    key += s.errorMessage;
    key += L'|';
    key += s.path;
    key += L'|';
    key += s.topology;
    key += L'|';
    key += std::to_wstring(s.videoWidth) + L"x" + std::to_wstring(s.videoHeight);
    key += L'|';
    key += std::to_wstring(static_cast<int>(s.fitMode));
    key += L'|';
    key += std::to_wstring(s.fpsCap);
    key += s.pluggedIn ? L'1' : L'0';
    key += s.batterySaver ? L'1' : L'0';
    key += s.occluded ? L'1' : L'0';
    return key;
}

}  // namespace

const wchar_t* PauseReasonLabel(PauseReason reason) {
    switch (reason) {
        case PauseReason::None: return L"正在播放";
        case PauseReason::NoVideo: return L"等待选择视频";
        case PauseReason::Suspended: return L"系统休眠中 · 已暂停";
        case PauseReason::Manual: return L"手动暂停";
        case PauseReason::Locked: return L"桌面已锁定 · 已暂停";
        case PauseReason::DisplayOff: return L"屏幕已关闭 · 已暂停";
        case PauseReason::BatterySaver: return L"节电模式 · 已暂停";
        case PauseReason::Battery: return L"使用电池 · 已暂停";
        case PauseReason::Occluded: return L"桌面被遮挡 · 已暂停";
        default: return L"已暂停";
    }
}

std::wstring StatusHeadline(const EngineStatus& status) {
    if (status.error) return status.hasVideo ? L"壁纸运行出错" : L"视频打开失败";
    if (!status.hasVideo) return L"等待选择视频";
    if (status.userPaused) return L"手动暂停";
    return PauseReasonLabel(status.reason);
}

WallpaperEngine::WallpaperEngine(HINSTANCE instance, HWND notifyWindow)
    : instance_(instance), notifyWindow_(notifyWindow) {}

WallpaperEngine::~WallpaperEngine() {
    Shutdown();
}

bool WallpaperEngine::Initialize(std::wstring* error) {
    (void)error;
    RegisterWallpaperWindowClass(instance_);
    initialized_ = true;
    RefreshPowerStatus();
    decision_ = {false, PauseReason::NoVideo};
    LogLine(L"Engine: initialized (graphics pipeline starts on demand)");
    UpdateStatus(false);
    return true;
}

void WallpaperEngine::Shutdown() {
    if (!initialized_ && !player_ && !graphics_.Device()) {
        shuttingDown_ = true;
        return;
    }
    if (shuttingDown_) return;
    shuttingDown_ = true;
    LogLine(L"Engine: shutdown begin");
    ReleasePipeline();
    initialized_ = false;
    LogLine(L"Engine: shutdown complete");
}

void WallpaperEngine::RefreshPowerStatus() {
    const bool previousPlugged = pluggedIn_;
    SYSTEM_POWER_STATUS power{};
    if (GetSystemPowerStatus(&power)) {
        pluggedIn_ = power.ACLineStatus != 0;  // 255 (unknown) is treated as plugged in
        batterySaver_ = power.SystemStatusFlag == 1;
        batteryPercent_ = power.BatteryLifePercent <= 100 ? static_cast<int>(power.BatteryLifePercent) : -1;
    }
    if (previousPlugged != pluggedIn_ && batteryOverride_) {
        batteryOverride_ = false;
        LogLine(L"Engine: battery override cleared after power source changed");
    }
}

bool WallpaperEngine::IsDesktopSample(HWND target, HWND surfaceWindow) {
    if (!target) return false;
    if (target == surfaceWindow || (surfaceWindow && IsChild(surfaceWindow, target))) return true;
    HWND current = target;
    for (int depth = 0; depth < 8 && current; ++depth) {
        wchar_t className[128] = {};
        if (GetClassNameW(current, className, static_cast<int>(std::size(className))) > 0) {
            if (wcscmp(className, L"Progman") == 0 || wcscmp(className, L"SHELLDLL_DefView") == 0 ||
                wcscmp(className, L"SysListView32") == 0 || wcscmp(className, L"WorkerW") == 0) {
                return true;
            }
        }
        HWND parent = GetParent(current);
        if (!parent || parent == GetDesktopWindow() || parent == current) break;
        current = parent;
    }
    return false;
}

bool WallpaperEngine::DetectOccluded() const {
    QUERY_USER_NOTIFICATION_STATE state = QUNS_ACCEPTS_NOTIFICATIONS;
    if (SUCCEEDED(SHQueryUserNotificationState(&state))) {
        if (state == QUNS_BUSY || state == QUNS_RUNNING_D3D_FULL_SCREEN || state == QUNS_PRESENTATION_MODE) return true;
    }
    RECT rect{};
    if (!surfaceReady_ || !surfaceWindow_ || !IsWindow(surfaceWindow_) || !GetWindowRect(surfaceWindow_, &rect)) {
        // When the wallpaper engine is hibernated there is no surface yet; sample the virtual
        // desktop instead so the same occlusion logic can decide when to wake it again.
        rect.left = GetSystemMetrics(SM_XVIRTUALSCREEN);
        rect.top = GetSystemMetrics(SM_YVIRTUALSCREEN);
        rect.right = rect.left + GetSystemMetrics(SM_CXVIRTUALSCREEN);
        rect.bottom = rect.top + GetSystemMetrics(SM_CYVIRTUALSCREEN);
    }
    const int left = rect.left;
    const int top = rect.top;
    const int width = rect.right - rect.left;
    const int height = rect.bottom - rect.top;
    if (width <= 0 || height <= 0) return false;

    constexpr int kCols = 14;
    constexpr int kRows = 8;
    int total = 0;
    int desktop = 0;
    for (int row = 0; row < kRows; ++row) {
        // Sample the main desktop area, avoiding top bars and the bottom taskbar band.
        const double fy = 0.11 + 0.70 * (row + 0.5) / kRows;
        for (int col = 0; col < kCols; ++col) {
            const double fx = 0.04 + 0.92 * (col + 0.5) / kCols;
            POINT pt{left + static_cast<LONG>(width * fx), top + static_cast<LONG>(height * fy)};
            HWND hit = WindowFromPoint(pt);
            if (!hit) continue;
            ++total;
            if (IsDesktopSample(hit, surfaceWindow_)) ++desktop;
        }
    }
    return total > 0 && desktop == 0;
}

void WallpaperEngine::DestroySurface() {
    if (player_) player_->SetPlaying(false);
    surface_.Destroy();
    if (surfaceWindow_ && IsWindow(surfaceWindow_)) {
        DestroyWindow(surfaceWindow_);
    }
    surfaceWindow_ = nullptr;
    surfaceReady_ = false;
}

bool WallpaperEngine::EnsureGraphics(std::wstring* error) {
    if (graphics_.Device() && player_) return true;
    std::wstring graphicsError;
    if (!graphics_.Initialize(&graphicsError)) {
        if (error) *error = graphicsError;
        return false;
    }
    player_ = std::make_unique<VideoPlayer>(notifyWindow_, &graphics_, &surface_);
    LogLine(L"Engine: graphics pipeline initialized lazily gpu=%ls adapter=%ls",
            graphics_.IsHardware() ? L"hardware" : L"warp", graphics_.AdapterName().c_str());
    return true;
}

void WallpaperEngine::TrimWorkingSetNow() {
    // Only called after decoder/surface/graphics have been released. This lets Windows discard
    // the now-idle graphics working set without causing per-frame page faults during playback.
    SetProcessWorkingSetSize(GetCurrentProcess(), static_cast<SIZE_T>(-1), static_cast<SIZE_T>(-1));
    LogLine(L"Engine: idle working set trimmed");
}

void WallpaperEngine::ReleasePipeline() {
    ++generation_;
    if (player_) player_->Close();
    DestroySurface();
    player_.reset();
    graphics_.Shutdown();
    hibernated_ = false;
    surfaceReady_ = false;
}

bool WallpaperEngine::Hibernate(std::wstring* error) {
    (void)error;
    if (hibernated_ || currentPath_.empty()) return true;
    if (player_) {
        resumePositionHns_ = player_->LastPresentedTimestamp();
        cachedVideoWidth_ = static_cast<int>(player_->Width());
        cachedVideoHeight_ = static_cast<int>(player_->Height());
        cachedSourceFps_ = player_->SourceFps();
        cachedDurationSec_ = player_->DurationSeconds();
        cachedPresentedFrames_ = player_->PresentedFrames();
        cachedDroppedFrames_ = player_->DroppedFrames();
        cachedGpuFrames_ = player_->UsesGpuFrames();
    }
    LogLine(L"Engine: hibernate at %.3fs (releasing decoder, swapchain and D3D device)",
            static_cast<double>(resumePositionHns_) / 10000000.0);
    ReleasePipeline();
    hibernated_ = true;
    TrimWorkingSetNow();
    return true;
}

bool WallpaperEngine::Wake(std::wstring* error) {
    if (!hibernated_) return true;
    if (currentPath_.empty()) {
        hibernated_ = false;
        return true;
    }
    hibernated_ = false;
    const std::wstring path = currentPath_;
    const LONGLONG resumeFrom = resumePositionHns_;
    LogLine(L"Engine: wake from hibernate at %.3fs", static_cast<double>(resumeFrom) / 10000000.0);
    std::wstring localError;
    if (!EnsureGraphics(&localError)) {
        error_ = true;
        errorMessage_ = localError;
        if (error) *error = localError;
        currentPath_.clear();
        return false;
    }
    if (!EnsureSurface(&localError)) {
        ReleasePipeline();
        resumePositionHns_ = 0;
        error_ = true;
        errorMessage_ = localError;
        if (error) *error = localError;
        currentPath_.clear();
        return false;
    }
    const UINT64 generation = ++generation_;
    if (!player_->Open(path, generation, true, config_.fpsCap, config_.fitMode, &localError, resumeFrom)) {
        ReleasePipeline();
        resumePositionHns_ = 0;
        error_ = true;
        errorMessage_ = localError.empty() ? L"恢复壁纸失败" : localError;
        if (error) *error = errorMessage_;
        currentPath_.clear();
        return false;
    }
    error_ = false;
    errorMessage_.clear();
    resumePositionHns_ = 0;
    return true;
}

bool WallpaperEngine::EnsureSurface(std::wstring* error, bool forceRecreate) {
    DesktopPlacement placement;
    std::wstring localError;
    if (!ProbeDesktop(&placement, &localError)) {
        if (error) *error = localError;
        return false;
    }
    const bool topologyChanged = !placement.SameTarget(placement_);
    const bool missing = !surfaceReady_ || !surfaceWindow_ || !IsWindow(surfaceWindow_);
    if (!forceRecreate && !missing && !topologyChanged) {
        return true;
    }

    LogLine(L"Engine: attach surface force=%d missing=%d topologyChanged=%d topology=%ls parent=0x%llx", forceRecreate ? 1 : 0, missing ? 1 : 0,
            topologyChanged ? 1 : 0, placement.topology.c_str(), static_cast<unsigned long long>(reinterpret_cast<uintptr_t>(placement.parent)));
    DestroySurface();
    placement_ = placement;

    surfaceWindow_ = CreateWallpaperWindow(instance_, placement_, &localError);
    if (!surfaceWindow_) {
        if (error) *error = localError;
        return false;
    }
    if (!surface_.Create(&graphics_, surfaceWindow_, placement_.width, placement_.height, &localError)) {
        if (error) *error = localError;
        DestroySurface();
        return false;
    }
    surfaceReady_ = true;
    if (player_ && player_->HasVideo() && !player_->HasError() && player_->Width() > 0) {
        if (!surface_.ConfigureVideo(player_->Width(), player_->Height(), config_.fitMode, &localError)) {
            if (error) *error = localError;
            DestroySurface();
            return false;
        }
        player_->OnSurfaceRecreated();
    }
    LogLine(L"Engine: surface attached hwnd=0x%llx topology=%ls size=%dx%d", static_cast<unsigned long long>(reinterpret_cast<uintptr_t>(surfaceWindow_)),
            placement_.topology.c_str(), placement_.width, placement_.height);
    return true;
}

bool WallpaperEngine::SetVideo(const std::wstring& path, const AppConfig& config, std::wstring* error) {
    if (shuttingDown_ || !initialized_) {
        if (error) *error = L"壁纸引擎尚未就绪";
        return false;
    }
    config_ = config;
    const std::wstring normalized = NormalizePath(path);
    if (!FileExists(normalized)) {
        const std::wstring message = L"找不到视频文件，请确认文件还在原来的位置。";
        if (error) *error = message;
        ReleasePipeline();
        resumePositionHns_ = 0;
        currentPath_.clear();
        TrimWorkingSetNow();
        error_ = true;
        errorMessage_ = message;
        decision_ = {false, PauseReason::NoVideo};
        UpdateStatus();
        return false;
    }

    // Starting a different video always tears down the old reader cleanly, so old callbacks
    // cannot write into the new surface and no stale frame remains if the new file fails.
    ReleasePipeline();
    currentPath_.clear();
    resumePositionHns_ = 0;
    error_ = false;
    errorMessage_.clear();
    LogLine(L"Engine: set video %ls generation=%llu", normalized.c_str(), static_cast<unsigned long long>(generation_));

    std::wstring localError;
    if (!EnsureGraphics(&localError)) {
        error_ = true;
        errorMessage_ = localError;
        if (error) *error = localError;
        decision_ = {false, PauseReason::NoVideo};
        UpdateStatus();
        return false;
    }
    if (!EnsureSurface(&localError)) {
        ReleasePipeline();
        TrimWorkingSetNow();
        error_ = true;
        errorMessage_ = localError;
        if (error) *error = localError;
        decision_ = {false, PauseReason::NoVideo};
        UpdateStatus();
        return false;
    }

    RefreshPowerStatus();
    occluded_ = config_.pauseWhenOccluded ? DetectOccluded() : false;
    PowerInputs inputs;
    inputs.hasVideo = true;
    inputs.userPaused = userPaused_;
    inputs.displayOn = displayOn_;
    inputs.sessionActive = sessionActive_;
    inputs.locked = locked_;
    inputs.suspended = suspended_;
    inputs.pluggedIn = pluggedIn_ || batteryOverride_;
    inputs.batterySaver = batterySaver_ && !batteryOverride_;
    inputs.occluded = occluded_;
    PowerPolicy policy{config_.pauseOnBattery, config_.pauseWhenOccluded, config_.pauseOnBatterySaver};
    const PlaybackDecision opening = DecidePlayback(inputs, policy);

    const UINT64 generation = ++generation_;
    if (!player_->Open(normalized, generation, opening.shouldPlay, config_.fpsCap, config_.fitMode, &localError)) {
        ReleasePipeline();
        TrimWorkingSetNow();
        error_ = true;
        errorMessage_ = localError.empty() ? L"视频打开失败，请尝试其他文件。" : localError;
        if (error) *error = errorMessage_;
        currentPath_.clear();
        decision_ = {false, PauseReason::NoVideo};
        UpdateStatus();
        LogLine(L"Engine: open failed %ls", errorMessage_.c_str());
        return false;
    }
    currentPath_ = normalized;
    error_ = false;
    errorMessage_.clear();
    EvaluateNow();
    return true;
}

void WallpaperEngine::ClearVideo() {
    LogLine(L"Engine: clear video");
    ReleasePipeline();
    resumePositionHns_ = 0;
    currentPath_.clear();
    error_ = false;
    errorMessage_.clear();
    decision_ = {false, PauseReason::NoVideo};
    TrimWorkingSetNow();
    UpdateStatus();
}

void WallpaperEngine::ApplyConfig(const AppConfig& config) {
    config_ = SanitizeConfig(config);
    if (player_) player_->UpdateSettings(config_.fpsCap, config_.fitMode);
    EvaluateNow();
}

void WallpaperEngine::SetUserPaused(bool paused) {
    if (userPaused_ == paused) return;
    userPaused_ = paused;
    LogLine(L"Engine: userPaused=%d", paused ? 1 : 0);
    EvaluateNow();
}

void WallpaperEngine::SetBatteryOverride(bool enabled) {
    if (batteryOverride_ == enabled) return;
    batteryOverride_ = enabled;
    LogLine(L"Engine: battery override=%d", enabled ? 1 : 0);
    EvaluateNow();
}

void WallpaperEngine::SyncPlayer() {
    if (!player_ || hibernated_) return;
    const bool hasVideo = !currentPath_.empty() && player_->HasVideo();
    if (player_->HasError()) {
        error_ = true;
        errorMessage_ = player_->ErrorText();
        player_->SetPlaying(false);
        return;
    }
    const bool want = decision_.shouldPlay && hasVideo && surfaceReady_ && !error_;
    player_->SetPlaying(want);
}

void WallpaperEngine::EvaluateNow() {
    if (shuttingDown_) return;
    RefreshPowerStatus();
    const bool hasVideo = !currentPath_.empty() && ((player_ && player_->HasVideo()) || hibernated_);
    PowerInputs inputs;
    inputs.hasVideo = hasVideo;
    inputs.userPaused = userPaused_;
    inputs.displayOn = displayOn_;
    inputs.sessionActive = sessionActive_;
    inputs.locked = locked_;
    inputs.suspended = suspended_;
    inputs.pluggedIn = pluggedIn_ || batteryOverride_;
    inputs.batterySaver = batterySaver_ && !batteryOverride_;
    if (hasVideo && config_.pauseWhenOccluded) {
        occluded_ = DetectOccluded();
    } else {
        occluded_ = false;
    }
    inputs.occluded = occluded_;
    const PowerPolicy policy{config_.pauseOnBattery, config_.pauseWhenOccluded, config_.pauseOnBatterySaver};
    const PauseReason previous = decision_.reason;
    const bool previousPlay = decision_.shouldPlay;
    decision_ = DecidePlayback(inputs, policy);
    const bool invisible = occluded_ || !displayOn_ || locked_ || !sessionActive_ || suspended_;
    if (decision_.shouldPlay && hibernated_ && !error_) {
        std::wstring wakeError;
        if (!Wake(&wakeError)) {
            LogLine(L"Engine: wake failed: %ls", wakeError.c_str());
        }
    } else if (!decision_.shouldPlay && hasVideo && !hibernated_ && invisible && !error_) {
        Hibernate(nullptr);
    }
    SyncPlayer();
    if (player_ && player_->HasError()) {
        error_ = true;
        errorMessage_ = player_->ErrorText();
    }
    if (previous != decision_.reason || previousPlay != decision_.shouldPlay) {
        LogLine(L"Engine: decision %d -> %d (%ls)", previousPlay ? 1 : 0, decision_.shouldPlay ? 1 : 0, PauseReasonLabel(decision_.reason));
    }
    UpdateStatus();
}

void WallpaperEngine::OnTimer() {
    if (shuttingDown_ || !initialized_) return;
    if (!currentPath_.empty() && player_) {
        DesktopPlacement probe;
        std::wstring probeError;
        const bool available = ProbeDesktop(&probe, &probeError);
        const bool windowGone = !surfaceReady_ || !surfaceWindow_ || !IsWindow(surfaceWindow_);
        const bool changed = available ? !probe.SameTarget(placement_) || probe.width != placement_.width || probe.height != placement_.height : true;
        if (!available || windowGone || changed) {
            if (!available) {
                if (surfaceReady_ || surfaceWindow_) DestroySurface();
                if (!error_) LogLine(L"Engine: desktop layer unavailable: %ls", probeError.c_str());
                error_ = true;
                errorMessage_ = probeError;
            } else {
                std::wstring attachError;
                if (EnsureSurface(&attachError, changed && !windowGone)) {
                    error_ = false;
                    errorMessage_.clear();
                } else {
                    error_ = true;
                    errorMessage_ = attachError;
                }
            }
        }
    }
    EvaluateNow();
}

void WallpaperEngine::OnPlayerEvent(PlayerEvent* event) {
    if (shuttingDown_ || !player_) {
        delete event;
        return;
    }
    player_->HandleEvent(event);
    delete event;
    if (player_->HasError()) {
        error_ = true;
        errorMessage_ = player_->ErrorText();
    }
    EvaluateNow();
}

void WallpaperEngine::OnFrameDue(UINT64 generation) {
    if (shuttingDown_ || !player_) return;
    player_->OnTimerDue(generation);
    if (player_->HasError()) {
        error_ = true;
        errorMessage_ = player_->ErrorText();
        EvaluateNow();
    }
}

void WallpaperEngine::OnDisplayChange() {
    if (shuttingDown_ || !initialized_ || currentPath_.empty() || hibernated_) return;
    LogLine(L"Engine: display change");
    std::wstring error;
    if (EnsureSurface(&error, true)) {
        error_ = false;
        errorMessage_.clear();
    } else {
        error_ = true;
        errorMessage_ = error;
    }
    EvaluateNow();
}

void WallpaperEngine::OnTaskbarCreated() {
    if (shuttingDown_ || !initialized_ || currentPath_.empty() || hibernated_) return;
    LogLine(L"Engine: taskbar recreated, reattaching");
    std::wstring error;
    if (EnsureSurface(&error, true)) {
        error_ = false;
        errorMessage_.clear();
    } else {
        error_ = true;
        errorMessage_ = error;
    }
    EvaluateNow();
}

void WallpaperEngine::OnPowerSetting(const POWERBROADCAST_SETTING* setting) {
    if (!setting) return;
    if (setting->PowerSetting == GUID_CONSOLE_DISPLAY_STATE && setting->DataLength >= sizeof(DWORD)) {
        DWORD state = 0;
        std::memcpy(&state, setting->Data, sizeof(state));
        displayOn_ = state != 0;
        LogLine(L"Engine: console display state=%lu", state);
        EvaluateNow();
    }
}

void WallpaperEngine::OnSessionChange(WPARAM wParam) {
    switch (wParam) {
        case WTS_SESSION_LOCK:
            locked_ = true;
            LogLine(L"Engine: session locked");
            break;
        case WTS_SESSION_UNLOCK:
            locked_ = false;
            LogLine(L"Engine: session unlocked");
            break;
        case WTS_CONSOLE_DISCONNECT:
            sessionActive_ = false;
            LogLine(L"Engine: console disconnected");
            break;
        case WTS_CONSOLE_CONNECT:
            sessionActive_ = true;
            LogLine(L"Engine: console connected");
            break;
        case WTS_REMOTE_DISCONNECT:
            sessionActive_ = false;
            LogLine(L"Engine: remote disconnected");
            break;
        case WTS_REMOTE_CONNECT:
            sessionActive_ = true;
            LogLine(L"Engine: remote connected");
            break;
        default:
            return;
    }
    EvaluateNow();
}

void WallpaperEngine::OnSuspend(bool suspended) {
    suspended_ = suspended;
    LogLine(L"Engine: suspended=%d", suspended ? 1 : 0);
    EvaluateNow();
}

void WallpaperEngine::OnPowerStatusChanged() {
    LogLine(L"Engine: power status changed");
    EvaluateNow();
}

void WallpaperEngine::UpdateStatus(bool notify) {
    EngineStatus next;
    next.initialized = initialized_;
    next.hasVideo = !currentPath_.empty() && ((player_ && player_->HasVideo()) || hibernated_);
    next.hasSurface = surfaceReady_;
    next.userPaused = userPaused_;
    next.reason = decision_.reason;
    next.error = error_ || (player_ && player_->HasError());
    next.errorMessage = errorMessage_;
    if (next.errorMessage.empty() && player_ && player_->HasError()) next.errorMessage = player_->ErrorText();
    next.path = currentPath_;
    next.topology = placement_.topology;
    next.fpsCap = config_.fpsCap;
    next.fitMode = config_.fitMode;
    next.pluggedIn = pluggedIn_;
    next.batterySaver = batterySaver_;
    next.occluded = occluded_;
    next.batteryPercent = batteryPercent_;
    next.shouldPlay = next.hasVideo && next.hasSurface && !next.error && decision_.shouldPlay;
    if (player_) {
        next.videoWidth = static_cast<int>(player_->Width());
        next.videoHeight = static_cast<int>(player_->Height());
        next.sourceFps = player_->SourceFps();
        next.durationSec = player_->DurationSeconds();
        next.presentedFrames = player_->PresentedFrames();
        next.droppedFrames = player_->DroppedFrames();
        next.gpuFrames = player_->UsesGpuFrames();
    } else if (hibernated_) {
        next.videoWidth = cachedVideoWidth_;
        next.videoHeight = cachedVideoHeight_;
        next.sourceFps = cachedSourceFps_;
        next.durationSec = cachedDurationSec_;
        next.presentedFrames = cachedPresentedFrames_;
        next.droppedFrames = cachedDroppedFrames_;
        next.gpuFrames = cachedGpuFrames_;
    }
    const std::wstring oldKey = initialized_ ? StatusKey(status_) : std::wstring();
    const std::wstring newKey = StatusKey(next);
    status_ = next;
    if (notify && !shuttingDown_ && notifyWindow_ && oldKey != newKey) {
        PostMessageW(notifyWindow_, WM_APP_ENGINE_CHANGED, 0, 0);
    }
}

}  // namespace lw
