#include "pch.h"
#include "frame_timer.h"
#include "util.h"

#include <cmath>

namespace lw {
namespace {
#ifndef CREATE_WAITABLE_TIMER_HIGH_RESOLUTION
#define CREATE_WAITABLE_TIMER_HIGH_RESOLUTION 0x00000002
#endif
}

bool FrameTimer::Start(HWND hwnd, UINT message, WPARAM generation) {
    Stop();
    hwnd_ = hwnd;
    message_ = message;
    generation_ = generation;
    timer_ = CreateWaitableTimerExW(nullptr, nullptr, CREATE_WAITABLE_TIMER_HIGH_RESOLUTION, TIMER_ALL_ACCESS);
    if (!timer_) {
        timer_ = CreateWaitableTimerW(nullptr, FALSE, nullptr);
        if (timer_) LogLine(L"FrameTimer: high-resolution timer unavailable, using standard timer");
    }
    cancel_ = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    stop_ = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    if (!timer_ || !cancel_ || !stop_) {
        Stop();
        return false;
    }
    thread_ = CreateThread(nullptr, 0, ThreadEntry, this, 0, nullptr);
    if (!thread_) {
        Stop();
        return false;
    }
    return true;
}

void FrameTimer::Schedule(double delayMs) {
    if (!timer_) return;
    const double clamped = std::clamp(delayMs, 0.1, 3600000.0);
    LARGE_INTEGER due{};
    due.QuadPart = -static_cast<LONGLONG>(std::llround(clamped * 10000.0));
    if (!SetWaitableTimer(timer_, &due, 0, nullptr, nullptr, FALSE)) {
        LogLine(L"FrameTimer: SetWaitableTimer failed err=%lu", GetLastError());
    }
}

void FrameTimer::Cancel() {
    if (cancel_) SetEvent(cancel_);
}

void FrameTimer::Stop() {
    if (stop_) SetEvent(stop_);
    if (thread_) {
        WaitForSingleObject(thread_, INFINITE);
        CloseHandle(thread_);
        thread_ = nullptr;
    }
    if (timer_) {
        CloseHandle(timer_);
        timer_ = nullptr;
    }
    if (cancel_) {
        CloseHandle(cancel_);
        cancel_ = nullptr;
    }
    if (stop_) {
        CloseHandle(stop_);
        stop_ = nullptr;
    }
    hwnd_ = nullptr;
    message_ = 0;
    generation_ = 0;
}

DWORD WINAPI FrameTimer::ThreadEntry(LPVOID param) {
    static_cast<FrameTimer*>(param)->ThreadMain();
    return 0;
}

void FrameTimer::ThreadMain() {
    HANDLE handles[3] = {timer_, cancel_, stop_};
    for (;;) {
        const DWORD wait = WaitForMultipleObjects(3, handles, FALSE, INFINITE);
        if (wait == WAIT_OBJECT_0 + 2) break;
        if (wait == WAIT_OBJECT_0) {
            if (!PostMessageW(hwnd_, message_, generation_, 0)) {
                LogLine(L"FrameTimer: PostMessage failed err=%lu", GetLastError());
                break;
            }
        }
        // cancel_ wakes us so a pending timer cannot fire after pause; loop back to wait.
    }
}

}  // namespace lw
