#include "core/pacing.h"

#include <algorithm>
#include <cmath>

namespace lw {
namespace {
constexpr double kEpsilonMs = 0.01;
}

FramePlan PlanFrame(double targetMs, double nowMs, const PacingState& state, double intervalMs) {
    if (intervalMs <= 0.0 || !state.hasSlot) {
        return {true, std::max(targetMs, nowMs)};
    }
    if (targetMs + kEpsilonMs < state.nextSlotMs) {
        return {false, 0.0};
    }
    // The slot grid only decides which frames are kept (rate limit); a kept frame is still
    // presented at its own source timestamp, never earlier just because a cap slot is earlier.
    return {true, std::max(targetMs, nowMs)};
}

void AcceptFrame(PacingState& state, double targetMs, double intervalMs) {
    if (intervalMs <= 0.0) {
        state.hasSlot = false;
        state.nextSlotMs = 0.0;
        return;
    }
    if (!state.hasSlot) {
        state.hasSlot = true;
        state.nextSlotMs = targetMs + intervalMs;
        return;
    }
    state.nextSlotMs += intervalMs;
    if (state.nextSlotMs <= targetMs + kEpsilonMs) {
        // Skip output slots for which no sample was presented.
        const double steps = std::floor((targetMs - state.nextSlotMs) / intervalMs + kEpsilonMs) + 1.0;
        state.nextSlotMs += steps * intervalMs;
    }
}

bool ShouldResyncAfterStall(double latenessMs, double capIntervalMs) {
    return latenessMs > std::max(80.0, 2.0 * capIntervalMs);
}

void ResetPacing(PacingState& state) {
    state = {};
}

}  // namespace lw
