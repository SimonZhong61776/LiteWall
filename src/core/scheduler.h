#pragma once

namespace lw {

enum class PauseReason {
    None,
    NoVideo,
    Suspended,
    Manual,
    Locked,
    DisplayOff,
    BatterySaver,
    Battery,
    Occluded,
};

struct PowerInputs {
    bool hasVideo = true;
    bool userPaused = false;
    bool displayOn = true;
    bool sessionActive = true;
    bool locked = false;
    bool suspended = false;
    bool pluggedIn = true;
    bool batterySaver = false;
    bool occluded = false;
};

struct PowerPolicy {
    bool pauseOnBattery = true;
    bool pauseWhenOccluded = true;
    bool pauseOnBatterySaver = true;
};

struct PlaybackDecision {
    bool shouldPlay = false;
    PauseReason reason = PauseReason::NoVideo;
};

PlaybackDecision DecidePlayback(const PowerInputs& in, const PowerPolicy& policy);

}  // namespace lw
