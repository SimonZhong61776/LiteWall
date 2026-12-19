#pragma once

namespace lw {

struct PacingState {
    bool hasSlot = false;
    double nextSlotMs = 0.0;
};

struct FramePlan {
    bool accept = true;
    double dueMs = 0.0;
};

// targetMs is on the video timeline in wall-clock milliseconds and frames arrive in timestamp
// order. When throttling is active (intervalMs > 0), frames are aligned to output slots
// spaced by intervalMs: samples are dropped until their timestamp reaches the next slot,
// then kept for presentation at max(its timestamp, current time). Slots only gate which
// frames survive; they never move a kept frame earlier than its source timestamp. This caps
// the average output rate while keeping playback anchored to both source and wall-clock time.
// intervalMs <= 0 disables throttling and every frame is due at max(targetMs, nowMs).
FramePlan PlanFrame(double targetMs, double nowMs, const PacingState& state, double intervalMs);

// Call after a frame was accepted.
void AcceptFrame(PacingState& state, double targetMs, double intervalMs);
void ResetPacing(PacingState& state);
bool ShouldResyncAfterStall(double latenessMs, double capIntervalMs);

}  // namespace lw
