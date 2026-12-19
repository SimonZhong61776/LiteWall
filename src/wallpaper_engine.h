#pragma once

#include "pch.h"
#include "core/config.h"
#include "core/scheduler.h"
#include "desktop_host.h"
#include "gfx.h"
#include "video_player.h"

namespace lw {

struct EngineStatus {
    bool initialized = false;
    bool hasVideo = false;
    bool hasSurface = false;
    bool shouldPlay = false;
    bool error = false;
    bool userPaused = false;
    PauseReason reason = PauseReason::NoVideo;
    std::wstring errorMessage;
    std::wstring path;
    std::wstring topology;
    int videoWidth = 0;
    int videoHeight = 0;
    double sourceFps = 30.0;
    double durationSec = 0.0;
    int fpsCap = 24;
    FitMode fitMode = FitMode::Cover;
    uint64_t presentedFrames = 0;
    uint64_t droppedFrames = 0;
    bool gpuFrames = false;
    bool pluggedIn = true;
    bool batterySaver = false;
    bool occluded = false;
    int batteryPercent = -1;
};

const wchar_t* PauseReasonLabel(PauseReason reason);
std::wstring StatusHeadline(const EngineStatus& status);

class WallpaperEngine {
public:
    WallpaperEngine(HINSTANCE instance, HWND notifyWindow);
    ~WallpaperEngine();
    WallpaperEngine(const WallpaperEngine&) = delete;
    WallpaperEngine& operator=(const WallpaperEngine&) = delete;

    bool Initialize(std::wstring* error);
    void Shutdown();
    bool SetVideo(const std::wstring& path, const AppConfig& config, std::wstring* error);
    void ClearVideo();
    void ApplyConfig(const AppConfig& config);
    void SetUserPaused(bool paused);
    bool UserPaused() const { return userPaused_; }
    void SetBatteryOverride(bool enabled);

    void EvaluateNow();
    void OnTimer();
    void OnPlayerEvent(PlayerEvent* event);
    void OnFrameDue(UINT64 generation);
    void OnDisplayChange();
    void OnTaskbarCreated();
    void OnPowerSetting(const POWERBROADCAST_SETTING* setting);
    void OnSessionChange(WPARAM wParam);
    void OnSuspend(bool suspended);
    void OnPowerStatusChanged();

    const EngineStatus& Status() const { return status_; }
    const DesktopPlacement& Placement() const { return placement_; }
    VideoPlayer* Player() const { return player_.get(); }

private:
    bool EnsureGraphics(std::wstring* error);
    bool EnsureSurface(std::wstring* error, bool forceRecreate = false);
    void DestroySurface();
    void ReleasePipeline();
    bool Hibernate(std::wstring* error);
    bool Wake(std::wstring* error);
    void TrimWorkingSetNow();
    void SyncPlayer();
    void UpdateStatus(bool notify = true);
    void RefreshPowerStatus();
    bool DetectOccluded() const;
    static bool IsDesktopSample(HWND target, HWND surfaceWindow);

    HINSTANCE instance_ = nullptr;
    HWND notifyWindow_ = nullptr;
    GraphicsDevice graphics_;
    VideoSurface surface_;
    std::unique_ptr<VideoPlayer> player_;
    AppConfig config_;
    DesktopPlacement placement_;
    HWND surfaceWindow_ = nullptr;
    bool surfaceReady_ = false;
    bool hibernated_ = false;
    bool initialized_ = false;
    bool shuttingDown_ = false;
    bool error_ = false;
    std::wstring errorMessage_;
    std::wstring currentPath_;
    LONGLONG resumePositionHns_ = 0;
    int cachedVideoWidth_ = 0;
    int cachedVideoHeight_ = 0;
    double cachedSourceFps_ = 30.0;
    double cachedDurationSec_ = 0.0;
    uint64_t cachedPresentedFrames_ = 0;
    uint64_t cachedDroppedFrames_ = 0;
    bool cachedGpuFrames_ = false;
    UINT64 generation_ = 0;
    bool userPaused_ = false;
    PlaybackDecision decision_;
    EngineStatus status_;

    bool displayOn_ = true;
    bool sessionActive_ = true;
    bool locked_ = false;
    bool suspended_ = false;
    bool pluggedIn_ = true;
    bool batterySaver_ = false;
    bool occluded_ = false;
    bool batteryOverride_ = false;
    int batteryPercent_ = -1;
};

}  // namespace lw
