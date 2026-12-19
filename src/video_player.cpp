#include "pch.h"
#include "video_player.h"
#include "messages.h"

#include <cmath>

namespace lw {
namespace {

class SourceCallback final : public IMFSourceReaderCallback {
public:
    SourceCallback(HWND hwnd, UINT64 generation) : hwnd_(hwnd), generation_(generation) {}

    STDMETHODIMP QueryInterface(REFIID riid, void** ppv) override {
        if (!ppv) return E_POINTER;
        if (riid == IID_IUnknown || riid == IID_IMFSourceReaderCallback) {
            *ppv = static_cast<IMFSourceReaderCallback*>(this);
            AddRef();
            return S_OK;
        }
        *ppv = nullptr;
        return E_NOINTERFACE;
    }
    STDMETHODIMP_(ULONG) AddRef() override { return static_cast<ULONG>(InterlockedIncrement(&refs_)); }
    STDMETHODIMP_(ULONG) Release() override {
        const LONG n = InterlockedDecrement(&refs_);
        if (n == 0) delete this;
        return static_cast<ULONG>(n);
    }

    STDMETHODIMP OnReadSample(HRESULT hrStatus, DWORD /*streamIndex*/, DWORD flags,
                              LONGLONG timestamp, IMFSample* sample) override {
        auto* event = new (std::nothrow) PlayerEvent();
        if (!event) return E_OUTOFMEMORY;
        event->generation = generation_;
        event->flags = flags;
        event->hr = hrStatus;
        if (FAILED(hrStatus) || (flags & MF_SOURCE_READERF_ERROR)) {
            event->kind = PlayerEvent::Kind::Error;
            event->hr = FAILED(hrStatus) ? hrStatus : E_FAIL;
        } else if (flags & MF_SOURCE_READERF_ENDOFSTREAM) {
            event->kind = PlayerEvent::Kind::EndOfStream;
            if (sample) event->sample = sample;
        } else if (sample) {
            event->kind = PlayerEvent::Kind::Sample;
            event->sample = sample;
            LONGLONG sampleTime = timestamp;
            if (SUCCEEDED(sample->GetSampleTime(&sampleTime))) timestamp = sampleTime;
            event->timestamp = timestamp;
        } else {
            event->kind = PlayerEvent::Kind::Empty;
        }
        if (!PostMessageW(hwnd_, WM_APP_PLAYER_EVENT, 0, reinterpret_cast<LPARAM>(event))) {
            delete event;
        }
        return S_OK;
    }

    STDMETHODIMP OnEvent(DWORD, IMFMediaEvent*) override { return S_OK; }
    STDMETHODIMP OnFlush(DWORD) override { return S_OK; }

private:
    volatile LONG refs_ = 1;
    HWND hwnd_ = nullptr;
    UINT64 generation_ = 0;
};

double QueryNowMs() {
    static LARGE_INTEGER frequency = [] {
        LARGE_INTEGER f{};
        QueryPerformanceFrequency(&f);
        return f;
    }();
    LARGE_INTEGER counter{};
    QueryPerformanceCounter(&counter);
    if (frequency.QuadPart <= 0) return static_cast<double>(GetTickCount64());
    return static_cast<double>(counter.QuadPart) * 1000.0 / static_cast<double>(frequency.QuadPart);
}

std::wstring FormatOpenErrorText(HRESULT hr) {
    std::wstring detail;
    switch (hr) {
        case MF_E_UNSUPPORTED_BYTESTREAM_TYPE:
            detail = L"系统没有识别出这个文件的视频格式";
            break;
        case MF_E_INVALIDMEDIATYPE:
        case MF_E_TOPO_CODEC_NOT_FOUND:
            detail = L"系统缺少对应的解码器。推荐使用 H.264 编码的 MP4，或安装 Windows 对应的视频扩展";
            break;
        case MF_E_SINK_NO_SAMPLES_PROCESSED:
        case MF_E_NO_MORE_TYPES:
            detail = L"文件中没有可用的视频流";
            break;
        case ERROR_FILE_NOT_FOUND:
        case HRESULT_FROM_WIN32(ERROR_FILE_NOT_FOUND):
            detail = L"找不到这个视频文件";
            break;
        case HRESULT_FROM_WIN32(ERROR_ACCESS_DENIED):
            detail = L"系统没有读取这个文件的权限";
            break;
        default:
            detail = L"视频打不开，可能文件已损坏或系统缺少对应解码器";
            break;
    }
    return detail + L"（" + HrHex(hr) + L"）";
}

}  // namespace

VideoPlayer::VideoPlayer(HWND notifyWindow, GraphicsDevice* gfx, VideoSurface* surface)
    : notifyWindow_(notifyWindow), gfx_(gfx), surface_(surface) {}

VideoPlayer::~VideoPlayer() {
    Close();
}

double VideoPlayer::NowMs() {
    return QueryNowMs();
}

std::wstring VideoPlayer::FormatOpenError(HRESULT hr) const {
    return FormatOpenErrorText(hr);
}

void VideoPlayer::SetFailure(const std::wstring& text, HRESULT hr) {
    if (state_ == State::Error && errorText_ == text) return;
    state_ = State::Error;
    errorText_ = text;
    errorHr_ = hr;
    inFlight_ = false;
    ClearQueue();
    timer_.Cancel();
    LogLine(L"VideoPlayer: ERROR %ls (hr=%ls)", text.c_str(), HrHex(hr).c_str());
}

void VideoPlayer::Close() {
    timer_.Stop();
    inFlight_ = false;
    ClearQueue();
    reader_.Reset();
    path_.clear();
    errorText_.clear();
    errorHr_ = S_OK;
    generation_ = 0;
    state_ = State::Closed;
    wantPlay_ = false;
    scheduleSet_ = false;
    width_ = 0;
    height_ = 0;
    sourceFps_ = 30.0;
    durationSec_ = 0.0;
    ResetPacing(pacing_);
    presentedFrames_ = 0;
    droppedFrames_ = 0;
    gpuFramesSeen_ = false;
    loggedFirstFrame_ = false;
    ResetCycleStats();
    requestSentMs_ = 0.0;
    pendingDueMs_ = 0.0;
}

bool VideoPlayer::Open(const std::wstring& path, UINT64 generation, bool wantPlay, int fpsCap,
                       FitMode fitMode, std::wstring* error, LONGLONG startPositionHns) {
    Close();
    path_ = path;
    generation_ = generation;
    fpsCap_ = fpsCap;
    fitMode_ = fitMode;
    wantPlay_ = wantPlay;
    state_ = State::Closed;
    if (!gfx_ || !gfx_->DeviceManager() || !surface_) {
        if (error) *error = L"视频渲染器尚未初始化";
        return false;
    }
    if (!timer_.Start(notifyWindow_, WM_APP_FRAME_DUE, static_cast<WPARAM>(generation_))) {
        if (error) *error = L"无法启动帧定时器";
        return false;
    }

    ComPtr<IMFAttributes> attributes;
    HRESULT hr = MFCreateAttributes(&attributes, 6);
    if (FAILED(hr) || !attributes) {
        if (error) *error = FormatOpenError(hr);
        Close();
        return false;
    }
    ComPtr<IMFSourceReaderCallback> callback;
    callback.Attach(new SourceCallback(notifyWindow_, generation_));
    hr = attributes->SetUnknown(MF_SOURCE_READER_ASYNC_CALLBACK, callback.Get());
    if (SUCCEEDED(hr)) hr = attributes->SetUnknown(MF_SOURCE_READER_D3D_MANAGER, gfx_->DeviceManager());
    if (SUCCEEDED(hr)) hr = attributes->SetUINT32(MF_SOURCE_READER_ENABLE_ADVANCED_VIDEO_PROCESSING, TRUE);
    if (SUCCEEDED(hr)) hr = attributes->SetUINT32(MF_READWRITE_ENABLE_HARDWARE_TRANSFORMS, TRUE);
    if (SUCCEEDED(hr)) hr = attributes->SetUINT32(MF_SOURCE_READER_DISABLE_DXVA, FALSE);
    if (SUCCEEDED(hr)) hr = attributes->SetUINT32(MF_LOW_LATENCY, TRUE);
    if (FAILED(hr)) {
        if (error) *error = FormatOpenError(hr);
        Close();
        return false;
    }

    ComPtr<IMFByteStream> stream;
    hr = MFCreateFile(MF_ACCESSMODE_READ, MF_OPENMODE_FAIL_IF_NOT_EXIST, MF_FILEFLAGS_NONE, path_.c_str(), &stream);
    if (FAILED(hr) || !stream) {
        if (error) *error = FormatOpenError(hr);
        Close();
        return false;
    }
    hr = MFCreateSourceReaderFromByteStream(stream.Get(), attributes.Get(), &reader_);
    if (FAILED(hr) || !reader_) {
        if (error) *error = FormatOpenError(hr);
        Close();
        return false;
    }

    hr = reader_->SetStreamSelection(static_cast<DWORD>(MF_SOURCE_READER_ALL_STREAMS), FALSE);
    if (SUCCEEDED(hr)) hr = reader_->SetStreamSelection(static_cast<DWORD>(MF_SOURCE_READER_FIRST_VIDEO_STREAM), TRUE);
    if (FAILED(hr)) {
        if (error) *error = FormatOpenError(hr);
        Close();
        return false;
    }

    ComPtr<IMFMediaType> nativeType;
    hr = reader_->GetCurrentMediaType(static_cast<DWORD>(MF_SOURCE_READER_FIRST_VIDEO_STREAM), &nativeType);
    GUID major = {};
    if (SUCCEEDED(hr) && nativeType) hr = nativeType->GetGUID(MF_MT_MAJOR_TYPE, &major);
    if (FAILED(hr) || major != MFMediaType_Video) {
        if (error) *error = L"这个文件里没有可播放的视频画面";
        Close();
        return false;
    }

    ComPtr<IMFMediaType> wanted;
    hr = MFCreateMediaType(&wanted);
    if (SUCCEEDED(hr)) hr = wanted->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Video);
    if (SUCCEEDED(hr)) hr = wanted->SetGUID(MF_MT_SUBTYPE, MFVideoFormat_NV12);
    if (SUCCEEDED(hr)) hr = reader_->SetCurrentMediaType(static_cast<DWORD>(MF_SOURCE_READER_FIRST_VIDEO_STREAM), nullptr, wanted.Get());
    if (FAILED(hr)) {
        if (error) *error = FormatOpenError(hr);
        LogLine(L"VideoPlayer: NV12 negotiation failed hr=%ls path=%ls", HrHex(hr).c_str(), path_.c_str());
        Close();
        return false;
    }
    ComPtr<IMFMediaType> actual;
    hr = reader_->GetCurrentMediaType(static_cast<DWORD>(MF_SOURCE_READER_FIRST_VIDEO_STREAM), &actual);
    if (FAILED(hr) || !actual) {
        if (error) *error = FormatOpenError(hr);
        Close();
        return false;
    }
    UINT32 width = 0, height = 0;
    hr = MFGetAttributeSize(actual.Get(), MF_MT_FRAME_SIZE, &width, &height);
    if (FAILED(hr) || width == 0 || height == 0) {
        MFVideoArea area{};
        if (SUCCEEDED(actual->GetBlob(MF_MT_MINIMUM_DISPLAY_APERTURE, reinterpret_cast<UINT8*>(&area), sizeof(area), nullptr))) {
            width = area.Area.cx;
            height = area.Area.cy;
        }
    }
    if (width < 2 || height < 2) {
        if (error) *error = L"视频分辨率无效";
        Close();
        return false;
    }
    width_ = width;
    height_ = height;
    sourceFps_ = 30.0;
    UINT32 rateNum = 0, rateDen = 0;
    if (SUCCEEDED(MFGetAttributeRatio(actual.Get(), MF_MT_FRAME_RATE, &rateNum, &rateDen)) && rateDen != 0 && rateNum != 0) {
        const double fps = static_cast<double>(rateNum) / rateDen;
        if (fps >= 1.0 && fps <= 240.0) sourceFps_ = fps;
    }
    durationSec_ = 0.0;
    PROPVARIANT duration;
    PropVariantInit(&duration);
    if (SUCCEEDED(reader_->GetPresentationAttribute(static_cast<DWORD>(MF_SOURCE_READER_MEDIASOURCE), MF_PD_DURATION, &duration))) {
        if (duration.vt == VT_UI8) durationSec_ = static_cast<double>(duration.uhVal.QuadPart) / 10000000.0;
        else if (duration.vt == VT_I8) durationSec_ = static_cast<double>(duration.hVal.QuadPart) / 10000000.0;
    }
    PropVariantClear(&duration);

    if (startPositionHns > 0) {
        PROPVARIANT position;
        PropVariantInit(&position);
        position.vt = VT_I8;
        position.hVal.QuadPart = startPositionHns;
        const HRESULT seekHr = reader_->SetCurrentPosition(GUID_NULL, position);
        PropVariantClear(&position);
        if (FAILED(seekHr)) {
            LogLine(L"VideoPlayer: resume seek to %.3fs failed hr=%ls", static_cast<double>(startPositionHns) / 10000000.0, HrHex(seekHr).c_str());
        } else {
            LogLine(L"VideoPlayer: resume seek to %.3fs", static_cast<double>(startPositionHns) / 10000000.0);
        }
    }

    std::wstring surfaceError;
    if (!surface_->ConfigureVideo(width_, height_, fitMode_, &surfaceError)) {
        if (error) *error = L"视频输出画布初始化失败：" + surfaceError;
        Close();
        return false;
    }

    ResetPacing(pacing_);
    scheduleSet_ = false;
    ClearQueue();
    state_ = State::Priming;
    LogLine(L"VideoPlayer: opened %ls %ux%u fps=%.3f dur=%.2fs cap=%d", path_.c_str(), width_, height_, sourceFps_, durationSec_, fpsCap_);
    if (!RequestNext()) {
        if (error) *error = errorText_;
        return false;
    }
    return true;
}

bool VideoPlayer::RequestNext() {
    if (!reader_ || (state_ != State::Playing && state_ != State::Priming)) return false;
    if (inFlight_) return true;
    inFlight_ = true;
    const HRESULT hr = reader_->ReadSample(static_cast<DWORD>(MF_SOURCE_READER_FIRST_VIDEO_STREAM), 0, nullptr, nullptr, nullptr, nullptr);
    if (FAILED(hr)) {
        inFlight_ = false;
        SetFailure(L"读取视频帧失败（" + HrHex(hr) + L"）", hr);
        return false;
    }
    requestSentMs_ = NowMs();
    return true;
}

void VideoPlayer::ClearQueue() {
    queue_.clear();
    eosPending_ = false;
    awaitingDue_ = false;
}

void VideoPlayer::PumpDecode() {
    if (!reader_ || (state_ != State::Playing && state_ != State::Priming)) return;
    if (inFlight_ || eosPending_) return;
    if (state_ == State::Playing && queue_.size() >= kPrefetchDepth) return;
    RequestNext();
}

void VideoPlayer::ResetCycleStats() {
    cycleHasLastFrame_ = false;
    cycleLastFrameStartMs_ = 0.0;
    cycleMaxIntervalMs_ = 0.0;
    cycleSumIntervalMs_ = 0.0;
    cycleLastTargetMs_ = 0.0;
    cycleMaxStartLateMs_ = 0.0;
    cycleSumStartLateMs_ = 0.0;
    cycleMaxDecodeMs_ = 0.0;
    cycleSumDecodeMs_ = 0.0;
    cycleIntervals_ = 0;
    cycleSlowIntervals_ = 0;
    cycleLateFrames_ = 0;
    cycleDecodeSamples_ = 0;
}

void VideoPlayer::RecordFrameTiming(double frameStartMs, double timelineTargetMs, LONGLONG timestamp) {
    const double startLate = frameStartMs - timelineTargetMs;
    cycleMaxStartLateMs_ = std::max(cycleMaxStartLateMs_, startLate);
    cycleSumStartLateMs_ += startLate;
    if (startLate > 25.0) ++cycleLateFrames_;
    if (cycleHasLastFrame_) {
        const double interval = frameStartMs - cycleLastFrameStartMs_;
        if (interval > 0.0) {
            ++cycleIntervals_;
            cycleSumIntervalMs_ += interval;
            cycleMaxIntervalMs_ = std::max(cycleMaxIntervalMs_, interval);
            // Expected gap for this pair follows the accepted frames' own timestamps, so
            // intentional cap-drops (e.g. 30 fps onto a 24 fps grid) are not counted as stalls.
            const double expected = std::max(8.0, timelineTargetMs - cycleLastTargetMs_);
            const double missBy = interval - expected;
            const double missTolerance = std::max(expected * 0.5, 8.0);
            if (missBy > missTolerance) {
                ++cycleSlowIntervals_;
                if (missBy > std::max(expected * 0.75, 12.0)) {
                    LogLine(L"VideoPlayer: PACING_MISS frame ts=%.3fs interval=%.1fms expected=%.1fms missBy=%.1fms startLate=%.1fms",
                            static_cast<double>(timestamp) / 10000000.0, interval, expected, missBy, startLate);
                }
            }
        }
    }
    cycleLastFrameStartMs_ = frameStartMs;
    cycleLastTargetMs_ = timelineTargetMs;
    cycleHasLastFrame_ = true;
}

void VideoPlayer::LogCycleStats(const wchar_t* reason) {
    const uint32_t frames = cycleIntervals_ + (cycleHasLastFrame_ ? 1u : 0u);
    if (frames == 0) return;
    const double avgInterval = cycleIntervals_ ? cycleSumIntervalMs_ / cycleIntervals_ : 0.0;
    const double avgStartLate = frames ? cycleSumStartLateMs_ / frames : 0.0;
    const double avgDecode = cycleDecodeSamples_ ? cycleSumDecodeMs_ / cycleDecodeSamples_ : 0.0;
    LogLine(L"VideoPlayer: cycle[%ls] frames=%u avgInterval=%.1fms maxInterval=%.1fms pacingMisses=%u maxStartLate=%.1fms avgStartLate=%.1fms late>25ms=%u avgDecode=%.1fms maxDecode=%.1fms",
            reason, frames, avgInterval, cycleMaxIntervalMs_, cycleSlowIntervals_, cycleMaxStartLateMs_, avgStartLate,
            cycleLateFrames_, avgDecode, cycleMaxDecodeMs_);
}

void VideoPlayer::SetPlaying(bool shouldPlay) {
    wantPlay_ = shouldPlay;
    if (state_ == State::Closed || state_ == State::Error) return;
    if (shouldPlay) {
        if (state_ == State::Paused) {
            state_ = State::Playing;
            scheduleSet_ = false;
            ResetPacing(pacing_);
            ResetCycleStats();
            ClearQueue();
            timer_.Cancel();
            LogLine(L"VideoPlayer: resume");
            PumpDecode();
        }
        // While priming, the first frame is always presented and wantPlay_ decides the next state.
    } else {
        if (state_ == State::Playing) {
            state_ = State::Paused;
            LogCycleStats(L"pause");
            ResetCycleStats();
            ClearQueue();
            timer_.Cancel();
            LogLine(L"VideoPlayer: pause");
        }
        // If priming, keep decoding until the first frame is ready, then park in Paused.
    }
}

void VideoPlayer::UpdateSettings(int fpsCap, FitMode fitMode) {
    if (fpsCap_ != fpsCap || fitMode_ != fitMode) LogLine(L"VideoPlayer: settings fps=%d fit=%d", fpsCap, static_cast<int>(fitMode));
    fpsCap_ = fpsCap;
    fitMode_ = fitMode;
    if (surface_) {
        std::wstring fitError;
        if (!surface_->SetFitMode(fitMode, &fitError)) {
            LogLine(L"VideoPlayer: fit change failed: %ls", fitError.c_str());
        }
    }
    ResetPacing(pacing_);
    scheduleSet_ = false;
    ResetCycleStats();
    if (state_ == State::Playing) {
        timer_.Cancel();
        ClearQueue();
        PumpDecode();
    }
}

void VideoPlayer::OnSurfaceRecreated() {
    if (state_ == State::Closed || state_ == State::Error || !reader_) return;
    timer_.Cancel();
    ClearQueue();
    scheduleSet_ = false;
    ResetPacing(pacing_);
    LogCycleStats(L"reattach");
    ResetCycleStats();
    state_ = State::Priming;
    LogLine(L"VideoPlayer: surface recreated, re-priming");
    if (!inFlight_) RequestNext();
}

void VideoPlayer::LoopToStart() {
    LogCycleStats(L"loop");
    PROPVARIANT position;
    PropVariantInit(&position);
    position.vt = VT_I8;
    position.hVal.QuadPart = 0;
    const HRESULT hr = reader_ ? reader_->SetCurrentPosition(GUID_NULL, position) : E_UNEXPECTED;
    PropVariantClear(&position);
    if (FAILED(hr)) {
        SetFailure(L"视频循环回到开头失败（" + HrHex(hr) + L"）", hr);
        return;
    }
    scheduleSet_ = false;
    ClearQueue();
    ResetPacing(pacing_);
    ResetCycleStats();
    timer_.Cancel();
    LogLine(L"VideoPlayer: loop -> 0 (presented=%llu dropped=%llu)", static_cast<unsigned long long>(presentedFrames_), static_cast<unsigned long long>(droppedFrames_));
    RequestNext();
}

void VideoPlayer::PresentPrimed(IMFSample* sample, LONGLONG timestamp) {
    if (!PresentSample(sample)) return;
    ++presentedFrames_;
    lastPresentedTs_ = timestamp;
    ClearQueue();
    ResetPacing(pacing_);
    ResetCycleStats();
    baseMedia_ = timestamp;
    baseWallMs_ = NowMs();
    cycleHasLastFrame_ = true;
    cycleLastFrameStartMs_ = baseWallMs_;
    scheduleSet_ = true;
    if (wantPlay_) {
        state_ = State::Playing;
        PumpDecode();
    } else {
        state_ = State::Paused;
        timer_.Cancel();
    }
    LogLine(L"VideoPlayer: primed ts=%.3fs -> state=%d", static_cast<double>(timestamp) / 10000000.0, static_cast<int>(state_));
}

void VideoPlayer::ProcessQueue() {
    if (state_ != State::Playing) return;
    while (!queue_.empty()) {
        const LONGLONG timestamp = queue_.front().timestamp;
        const double now = NowMs();
        if (!scheduleSet_ || timestamp < baseMedia_ || timestamp - baseMedia_ > 6LL * 3600LL * 10000000LL) {
            baseMedia_ = timestamp;
            baseWallMs_ = now;
            scheduleSet_ = true;
            ResetPacing(pacing_);
            LogLine(L"VideoPlayer: timeline base ts=%.3fs", static_cast<double>(timestamp) / 10000000.0);
        }
        double target = baseWallMs_ + static_cast<double>(timestamp - baseMedia_) / 10000.0;
        // Slots gate the average rate; accepted frames are still due at their own timestamps.
        const double interval = 1000.0 / static_cast<double>(max(1, fpsCap_));
        // After an OS-level pause (DWM/system starvation, sleep hiccup, GPU reset) the original
        // wall-clock anchor would make every following frame "late"; presenting the queued
        // frames back-to-back to catch up looks like fast-forward judder. Re-anchor at the
        // current sample instead: one visible pause, then immediately back to the normal cadence.
        const double lateness = now - target;
        if (ShouldResyncAfterStall(lateness, interval)) {
            LogLine(L"VideoPlayer: timeline resync after stall=%.1fms ts=%.3fs", lateness,
                    static_cast<double>(timestamp) / 10000000.0);
            baseMedia_ = timestamp;
            baseWallMs_ = now;
            ResetPacing(pacing_);
            target = now;
        }
        const FramePlan plan = PlanFrame(target, now, pacing_, interval);
        if (!plan.accept) {
            ++droppedFrames_;
            queue_.pop_front();
            PumpDecode();
            continue;
        }
        if (plan.dueMs <= now + 0.5) {
            ComPtr<IMFSample> sample = queue_.front().sample;
            queue_.pop_front();
            awaitingDue_ = false;
            const double frameStart = NowMs();
            RecordFrameTiming(frameStart, target, timestamp);
            if (!PresentSample(sample.Get())) return;
            ++presentedFrames_;
            lastPresentedTs_ = timestamp;
            AcceptFrame(pacing_, target, interval);
            PumpDecode();
            continue;
        }
        awaitingDue_ = true;
        pendingTimestamp_ = timestamp;
        pendingTargetMs_ = target;
        pendingIntervalMs_ = interval;
        pendingDueMs_ = plan.dueMs;
        timer_.Schedule(plan.dueMs - now);
        return;
    }
    awaitingDue_ = false;
    if (eosPending_ && state_ == State::Playing) {
        LoopToStart();
    }
}

void VideoPlayer::OnTimerDue(UINT64 generation) {
    if (generation != generation_ || state_ != State::Playing || !awaitingDue_ || queue_.empty()) return;
    awaitingDue_ = false;
    const LONGLONG timestamp = queue_.front().timestamp;
    ComPtr<IMFSample> sample = queue_.front().sample;
    queue_.pop_front();
    const double frameStart = NowMs();
    RecordFrameTiming(frameStart, pendingTargetMs_, timestamp);
    if (!PresentSample(sample.Get())) return;
    ++presentedFrames_;
    lastPresentedTs_ = timestamp;
    AcceptFrame(pacing_, pendingTargetMs_, pendingIntervalMs_);
    PumpDecode();
    ProcessQueue();
}

bool VideoPlayer::HandleEvent(PlayerEvent* event) {
    if (!event || event->generation != generation_ || state_ == State::Closed) return false;
    inFlight_ = false;
    if (state_ == State::Playing && event->kind == PlayerEvent::Kind::Sample && requestSentMs_ > 0.0) {
        const double rtt = std::max(0.0, NowMs() - requestSentMs_);
        cycleMaxDecodeMs_ = std::max(cycleMaxDecodeMs_, rtt);
        cycleSumDecodeMs_ += rtt;
        ++cycleDecodeSamples_;
    }
    if (event->kind == PlayerEvent::Kind::Error) {
        SetFailure(FormatOpenErrorText(event->hr), event->hr);
        return true;
    }
    if (state_ == State::Error) return true;
    if (event->kind == PlayerEvent::Kind::EndOfStream) {
        if (state_ == State::Paused) return true;
        eosPending_ = true;
        if (queue_.empty()) {
            if (state_ == State::Playing || state_ == State::Priming) LoopToStart();
        } else if (state_ == State::Playing && !awaitingDue_) {
            ProcessQueue();
        }
        return true;
    }
    if (event->kind == PlayerEvent::Kind::Empty) {
        PumpDecode();
        return true;
    }
    if (!event->sample) return true;
    if (state_ == State::Paused) return true;
    if (state_ == State::Priming) {
        PresentPrimed(event->sample.Get(), event->timestamp);
        return true;
    }
    if (state_ == State::Playing) {
        queue_.push_back({event->sample, event->timestamp});
        PumpDecode();
        ProcessQueue();
    }
    return true;
}

bool VideoPlayer::PresentSample(IMFSample* sample) {
    if (!sample || !surface_) {
        SetFailure(L"视频帧为空", E_FAIL);
        return false;
    }
    ComPtr<IMFMediaBuffer> buffer;
    HRESULT hr = sample->GetBufferByIndex(0, &buffer);
    if (FAILED(hr) || !buffer) {
        SetFailure(L"获取视频帧缓冲失败（" + HrHex(hr) + L"）", hr);
        return false;
    }
    std::wstring surfaceError;
    ComPtr<IMFDXGIBuffer> dxgiBuffer;
    if (SUCCEEDED(buffer.As(&dxgiBuffer)) && dxgiBuffer) {
        ComPtr<ID3D11Texture2D> texture;
        hr = dxgiBuffer->GetResource(__uuidof(ID3D11Texture2D), reinterpret_cast<void**>(texture.GetAddressOf()));
        if (FAILED(hr) || !texture) {
            SetFailure(L"获取 GPU 解码纹理失败（" + HrHex(hr) + L"）", hr);
            return false;
        }
        UINT slice = 0;
        if (FAILED(dxgiBuffer->GetSubresourceIndex(&slice))) slice = 0;
        if (!loggedFirstFrame_) {
            D3D11_TEXTURE2D_DESC desc{};
            texture->GetDesc(&desc);
            LogLine(L"VideoPlayer: first frame is GPU texture format=%d %ux%u slice=%u", static_cast<int>(desc.Format), desc.Width, desc.Height, slice);
            loggedFirstFrame_ = true;
        }
        if (!surface_->PresentTexture(texture.Get(), slice, &surfaceError)) {
            SetFailure(L"显示视频帧失败：" + surfaceError, hr);
            return false;
        }
        gpuFramesSeen_ = true;
        return true;
    }

    // Software decoders can hand back system-memory NV12 even with a D3D manager.
    ComPtr<IMF2DBuffer> buffer2d;
    if (SUCCEEDED(buffer.As(&buffer2d)) && buffer2d) {
        BYTE* scanline0 = nullptr;
        LONG pitch = 0;
        hr = buffer2d->Lock2D(&scanline0, &pitch);
        if (FAILED(hr) || !scanline0 || pitch == 0) {
            SetFailure(L"锁定 CPU 视频帧失败（" + HrHex(hr) + L"）", hr);
            return false;
        }
        if (pitch > 0) {
            const bool ok = surface_->PresentNv12Cpu(scanline0, pitch, pitch, static_cast<int>(width_), static_cast<int>(height_), &surfaceError);
            buffer2d->Unlock2D();
            if (!ok) {
                SetFailure(L"显示 CPU 视频帧失败：" + surfaceError, hr);
                return false;
            }
            if (!loggedFirstFrame_) {
                LogLine(L"VideoPlayer: first frame is CPU NV12 (2D buffer)");
                loggedFirstFrame_ = true;
            }
            return true;
        }
        // Bottom-up buffers are rare for decoded video; unlock and use the contiguous copy path.
        buffer2d->Unlock2D();
    }

    ComPtr<IMFMediaBuffer> contiguous;
    hr = sample->ConvertToContiguousBuffer(&contiguous);
    BYTE* data = nullptr;
    DWORD maxLength = 0, currentLength = 0;
    if (SUCCEEDED(hr) && contiguous) hr = contiguous->Lock(&data, &maxLength, &currentLength);
    if (FAILED(hr) || !data) {
        if (contiguous) contiguous->Unlock();
        SetFailure(L"锁定 CPU 视频帧失败（" + HrHex(hr) + L"）", hr);
        return false;
    }
    const bool ok = surface_->PresentNv12Cpu(data, static_cast<int>(width_), static_cast<int>(width_),
                                             static_cast<int>(width_), static_cast<int>(height_), &surfaceError);
    contiguous->Unlock();
    if (!ok) {
        SetFailure(L"显示 CPU 视频帧失败：" + surfaceError, hr);
        return false;
    }
    if (!loggedFirstFrame_) {
        LogLine(L"VideoPlayer: first frame is contiguous CPU NV12");
        loggedFirstFrame_ = true;
    }
    return true;
}

}  // namespace lw
