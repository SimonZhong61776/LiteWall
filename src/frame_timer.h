#pragma once

#include "pch.h"

namespace lw {

// A single sleeping worker plus a high-resolution waitable timer. It wakes only when
// a frame is due and posts one message; no busy polling is involved.
class FrameTimer {
public:
    FrameTimer() = default;
    ~FrameTimer() { Stop(); }
    FrameTimer(const FrameTimer&) = delete;
    FrameTimer& operator=(const FrameTimer&) = delete;

    bool Start(HWND hwnd, UINT message, WPARAM generation);
    void Schedule(double delayMs);
    void Cancel();
    void Stop();
    bool IsRunning() const { return thread_ != nullptr; }

private:
    static DWORD WINAPI ThreadEntry(LPVOID param);
    void ThreadMain();

    HWND hwnd_ = nullptr;
    UINT message_ = 0;
    WPARAM generation_ = 0;
    HANDLE timer_ = nullptr;
    HANDLE cancel_ = nullptr;
    HANDLE stop_ = nullptr;
    HANDLE thread_ = nullptr;
};

}  // namespace lw
