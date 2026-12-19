#include "pch.h"
#include "app.h"
#include "messages.h"
#include "util.h"

#include <shellapi.h>

namespace {

void EnablePerMonitorDpi() {
    using SetProcessDpiAwarenessContextFn = BOOL(WINAPI*)(DPI_AWARENESS_CONTEXT);
    if (HMODULE user32 = GetModuleHandleW(L"user32.dll")) {
        auto setContext = reinterpret_cast<SetProcessDpiAwarenessContextFn>(GetProcAddress(user32, "SetProcessDpiAwarenessContext"));
        if (setContext && setContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2)) return;
    }
    SetProcessDPIAware();
}

bool IsFlag(const wchar_t* arg, const wchar_t* flag) {
    return _wcsicmp(arg, flag) == 0;
}

}  // namespace

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE /*previous*/, PWSTR /*commandLine*/, int /*showCommand*/) {
    EnablePerMonitorDpi();
    lw::InitLogging();
    lw::LogLine(L"LiteWall starting");

    int argc = 0;
    wchar_t** argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    if (!argv) return 1;
    bool startHidden = false;
    std::wstring videoArg;
    for (int i = 1; i < argc; ++i) {
        if (IsFlag(argv[i], L"--autostart") || IsFlag(argv[i], L"--tray") || IsFlag(argv[i], L"--hidden") || IsFlag(argv[i], L"--minimized")) {
            startHidden = true;
        } else if (argv[i][0] != L'-' && videoArg.empty()) {
            videoArg = lw::NormalizePath(argv[i]);
        }
    }

    HANDLE singleInstance = CreateMutexW(nullptr, TRUE, L"Local\\LiteWall.SingleInstance");
    const bool alreadyRunning = singleInstance && GetLastError() == ERROR_ALREADY_EXISTS;
    if (alreadyRunning) {
        if (HWND existing = FindWindowW(L"LiteWall.Host", nullptr)) {
            if (!videoArg.empty()) {
                COPYDATASTRUCT data{};
                data.dwData = lw::COPYDATA_SET_VIDEO;
                data.cbData = static_cast<DWORD>((videoArg.size() + 1) * sizeof(wchar_t));
                data.lpData = videoArg.data();
                DWORD_PTR result = 0;
                SendMessageTimeoutW(existing, WM_COPYDATA, 0, reinterpret_cast<LPARAM>(&data), SMTO_ABORTIFHUNG, 4000, &result);
            } else if (!startHidden) {
                // A second, visible launch is an explicit user request: let the already-running
                // (possibly battery-paused, hidden) instance activate its panel and start playing.
                DWORD existingPid = 0;
                GetWindowThreadProcessId(existing, &existingPid);
                if (existingPid) AllowSetForegroundWindow(existingPid);
                lw::LogLine(L"LiteWall: manual activation forwarded to existing instance pid=%lu", existingPid);
                PostMessageW(existing, lw::WM_APP_SHOW_SETTINGS, 1, 0);
            }
        }
        if (singleInstance) CloseHandle(singleInstance);
        LocalFree(argv);
        return 0;
    }

    const HRESULT comHr = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    const HRESULT mfHr = MFStartup(MF_VERSION, MFSTARTUP_FULL);
    lw::LogLine(L"Runtime init com=%ls mf=%ls", lw::HrHex(comHr).c_str(), lw::HrHex(mfHr).c_str());

    int exitCode = 0;
    {
        lw::App app(instance, videoArg, startHidden);
        if (app.Initialize()) {
            exitCode = app.Run();
            app.RequestExit();
        } else {
            exitCode = 1;
            MessageBoxW(nullptr, L"轻幕初始化失败，请查看日志或重新启动。", L"轻幕", MB_OK | MB_ICONERROR);
        }
    }

    if (SUCCEEDED(mfHr)) MFShutdown();
    if (SUCCEEDED(comHr)) CoUninitialize();
    if (singleInstance) CloseHandle(singleInstance);
    LocalFree(argv);
    return exitCode;
}
