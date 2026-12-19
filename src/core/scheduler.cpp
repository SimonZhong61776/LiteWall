#include "core/scheduler.h"

namespace lw {

PlaybackDecision DecidePlayback(const PowerInputs& in, const PowerPolicy& policy) {
    if (!in.hasVideo) return {false, PauseReason::NoVideo};
    if (in.suspended) return {false, PauseReason::Suspended};
    if (in.userPaused) return {false, PauseReason::Manual};
    if (!in.sessionActive || in.locked) return {false, PauseReason::Locked};
    if (!in.displayOn) return {false, PauseReason::DisplayOff};
    if (in.batterySaver && policy.pauseOnBatterySaver) return {false, PauseReason::BatterySaver};
    if (!in.pluggedIn && policy.pauseOnBattery) return {false, PauseReason::Battery};
    if (in.occluded && policy.pauseWhenOccluded) return {false, PauseReason::Occluded};
    return {true, PauseReason::None};
}

}  // namespace lw
