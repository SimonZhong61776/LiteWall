#pragma once

#include "pch.h"
#include "core/geometry.h"
#include "core/pacing.h"
#include "frame_timer.h"
#include "gfx.h"
#include "util.h"

namespace lw {

struct PlayerEvent {
    enum class Kind {
        Sample,
        EndOfStream,
        Empty,
        Error,
    };
    Kind kind = Kind::Error;
    UINT64 generation = 0;
    ComPtr<IMFSample> sample;
    LONGLONG timestamp = 0;
    HRESULT hr = S_OK;
    DWORD flags = 0;
};

class VideoPlayer {
public:
    enum class State {
        Closed,
        Priming,
        Playing,
        Paused,
        Error,
    };

    VideoPlayer(HWND notifyWindow, GraphicsDevice* gfx, VideoSurface* surface);
    ~VideoPlayer();
    VideoPlayer(const VideoPlayer&) = delete;
    VideoPlayer& operator=(const VideoPlayer&) = delete;

    bool Open(const std::wstring& path, UINT64 generation, bool wantPlay, int fpsCap, FitMode fitMode, std::wstring* error,
              LONGLONG startPositionHns = 0);
    void Close();
    void SetPlaying(bool shouldPlay);
    bool HandleEvent(PlayerEvent* event);
    void OnTimerDue(UINT64 generation);
    void OnSurfaceRecreated();
    void UpdateSettings(int fpsCap, FitMode fitMode);

    State GetState() const { return state_; }
    bool HasVideo() const { return state_ != State::Closed && !path_.empty(); }
    bool HasError() const { return state_ == State::Error; }
    const std::wstring& ErrorText() const { return errorText_; }
    HRESULT ErrorCode() const { return errorHr_; }
    const std::wstring& Path() const { return path_; }
    UINT Width() const { return width_; }
    UINT Height() const { return height_; }
    double SourceFps() const { return sourceFps_; }
    double DurationSeconds() const { return durationSec_; }
    uint64_t PresentedFrames() const { return presentedFrames_; }
    uint64_t DroppedFrames() const { return droppedFrames_; }
    LONGLONG LastPresentedTimestamp() const { return lastPresentedTs_; }
    bool UsesGpuFrames() const { return gpuFramesSeen_; }
    bool WantsPlay() const { return wantPlay_; }

private:
    static double NowMs();
    bool RequestNext();
    void PumpDecode();
    void ProcessQueue();
    void ClearQueue();
    void ResetCycleStats();
    void RecordFrameTiming(double frameStartMs, double timelineTargetMs, LONGLONG timestamp);
    void LogCycleStats(const wchar_t* reason);
    bool PresentSample(IMFSample* sample);
    void PresentPrimed(IMFSample* sample, LONGLONG timestamp);
    void LoopToStart();
    void SetFailure(const std::wstring& text, HRESULT hr = S_OK);
    std::wstring FormatOpenError(HRESULT hr) const;

    HWND notifyWindow_ = nullptr;
    GraphicsDevice* gfx_ = nullptr;
    VideoSurface* surface_ = nullptr;
    FrameTimer timer_;
    ComPtr<IMFSourceReader> reader_;
    std::wstring path_;
    std::wstring errorText_;
    UINT64 generation_ = 0;
    State state_ = State::Closed;
    int fpsCap_ = 24;
    FitMode fitMode_ = FitMode::Cover;
    bool wantPlay_ = false;
    bool inFlight_ = false;
    bool awaitingDue_ = false;
    bool scheduleSet_ = false;
    bool eosPending_ = false;
    struct QueuedSample {
        ComPtr<IMFSample> sample;
        LONGLONG timestamp = 0;
    };
    static constexpr size_t kPrefetchDepth = 3;
    std::deque<QueuedSample> queue_;
    UINT width_ = 0;
    UINT height_ = 0;
    double sourceFps_ = 30.0;
    double durationSec_ = 0.0;
    HRESULT errorHr_ = S_OK;
    LONGLONG baseMedia_ = 0;
    LONGLONG lastPresentedTs_ = 0;
    LONGLONG pendingTimestamp_ = 0;
    double baseWallMs_ = 0.0;
    double pendingTargetMs_ = 0.0;
    double pendingIntervalMs_ = 0.0;
    double pendingDueMs_ = 0.0;
    double requestSentMs_ = 0.0;
    bool cycleHasLastFrame_ = false;
    double cycleLastFrameStartMs_ = 0.0;
    double cycleMaxIntervalMs_ = 0.0;
    double cycleSumIntervalMs_ = 0.0;
    double cycleLastTargetMs_ = 0.0;
    double cycleMaxStartLateMs_ = 0.0;
    double cycleSumStartLateMs_ = 0.0;
    double cycleMaxDecodeMs_ = 0.0;
    double cycleSumDecodeMs_ = 0.0;
    uint32_t cycleIntervals_ = 0;
    uint32_t cycleSlowIntervals_ = 0;
    uint32_t cycleLateFrames_ = 0;
    uint32_t cycleDecodeSamples_ = 0;
    PacingState pacing_;
    uint64_t presentedFrames_ = 0;
    uint64_t droppedFrames_ = 0;
    bool gpuFramesSeen_ = false;
    bool loggedFirstFrame_ = false;
};

}  // namespace lw
