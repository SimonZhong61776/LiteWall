#pragma once

#include "pch.h"

#include "core/config.h"
#include "settings_window.h"
#include "wallpaper_engine.h"

namespace lw {

class App {
public:
    App(HINSTANCE instance, std::wstring startupVideo, bool startHidden);
    ~App();
    App(const App&) = delete;
    App& operator=(const App&) = delete;

    bool Initialize();
    int Run();
    void RequestExit();

    void ShowSettings();
    void SetVideoFile(const std::wstring& path, bool showError, bool saveOnSuccess = true);
    void ChooseVideo();
    void TogglePause();
    void RestoreDesktop();
    void TogglePauseOnBattery();
    void TogglePauseWhenOccluded();
    void ToggleAutoStart();
    void SetFpsCap(int fps);
    void SetFitMode(FitMode mode);

    const AppConfig& Config() const { return config_; }
    WallpaperEngine* Engine() const { return engine_.get(); }
    SettingsWindow* Settings() const { return settingsWindow_.get(); }
    std::wstring PreviewVideoPath() const;

private:
    static LRESULT CALLBACK HostWindowProc(HWND hwnd, UINT message, WPARAM wParam, LPARAM lParam);
    LRESULT HandleHostMessage(UINT message, WPARAM wParam, LPARAM lParam);
    bool CreateHostWindow();
    void AddTrayIcon();
    void RemoveTrayIcon();
    void UpdateTray();
    void OnTrayMessage(WPARAM wParam, LPARAM lParam);
    void ShowTrayMenu();
    void HandleTrayCommand(UINT command);
    void HandleCopyData(const COPYDATASTRUCT* data);
    bool SyncAutoStart(bool enabled);
    void UpdateUi();
    void PersistConfig();

    HINSTANCE instance_ = nullptr;
    HWND host_ = nullptr;
    UINT taskbarCreatedMessage_ = 0;
    HICON iconSmall_ = nullptr;
    HICON iconBig_ = nullptr;
    NOTIFYICONDATAW tray_{};
    bool trayAdded_ = false;
    HPOWERNOTIFY displayNotify_ = nullptr;
    bool sessionNotify_ = false;

    std::unique_ptr<WallpaperEngine> engine_;
    std::unique_ptr<SettingsWindow> settingsWindow_;
    AppConfig config_;
    std::wstring dataDir_;
    std::wstring configPath_;
    std::wstring startupVideo_;
    std::wstring lastAttemptedPath_;
    bool startHidden_ = false;
    bool exiting_ = false;
    bool initialized_ = false;
    bool autoStartSyncFailed_ = false;
};

}  // namespace lw
