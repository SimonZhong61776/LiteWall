#pragma once

#include "pch.h"
#include <atomic>

namespace lw {

class App;

void ShutdownGdiplusRuntime();

struct ThumbnailRequestState {
    std::atomic<uint64_t> latest{0};
};

class SettingsWindow {
public:
    explicit SettingsWindow(App* app) : app_(app), thumbState_(std::make_shared<ThumbnailRequestState>()) {}
    ~SettingsWindow();
    SettingsWindow(const SettingsWindow&) = delete;
    SettingsWindow& operator=(const SettingsWindow&) = delete;

    void Register(HINSTANCE instance);
    void Create();
    void Destroy();
    void Show();
    void Hide();
    void OnStateChanged();
    void OnVideoChanged();
    HWND Hwnd() const { return hwnd_; }
    bool IsVisible() const { return hwnd_ && IsWindowVisible(hwnd_); }

private:
    enum class Hit {
        None,
        Header,
        Close,
        Minimize,
        ChooseVideo,
        PauseResume,
        RestoreDesktop,
        BatteryRow,
        OccludedRow,
        Fps15,
        Fps24,
        Fps30,
        Fps60,
        FitCover,
        FitContain,
        FitCenter,
        AutoStartRow,
    };

    static LRESULT CALLBACK WindowProc(HWND hwnd, UINT message, WPARAM wParam, LPARAM lParam);
    LRESULT HandleMessage(UINT message, WPARAM wParam, LPARAM lParam);
    void RecomputeMetrics(bool moveWindow);
    void CenterOnPrimaryWorkArea();
    void EnsureBackbuffer(int width, int height);
    void ReleaseBackbuffer();
    void Paint();
    void LoadThumbnail();
    void ReleaseThumbnail();
    void OnThumbnailReady(uint64_t requestId, HBITMAP hbitmap);
    Hit HitTest(float xDip, float yDip) const;
    void Activate(Hit hit);
    bool IsHitDisabled(Hit hit) const;
    bool IsInteractive(Hit hit) const;

    App* app_ = nullptr;
    HINSTANCE instance_ = nullptr;
    HWND hwnd_ = nullptr;
    UINT dpi_ = 96;
    float scale_ = 1.0f;
    int pixelWidth_ = 0;
    int pixelHeight_ = 0;
    HDC memDc_ = nullptr;
    HBITMAP bitmap_ = nullptr;
    HBITMAP oldBitmap_ = nullptr;
    Gdiplus::Bitmap* thumbnail_ = nullptr;
    std::wstring thumbPath_;
    std::wstring thumbPendingPath_;
    std::shared_ptr<ThumbnailRequestState> thumbState_;
    int thumbWidth_ = 0;
    int thumbHeight_ = 0;
    Hit hot_ = Hit::None;
    Hit pressed_ = Hit::None;
    bool trackingMouse_ = false;
    bool hasBeenShown_ = false;
};

}  // namespace lw
