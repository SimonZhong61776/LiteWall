#pragma once

#include <string>

#include "core/geometry.h"

namespace lw {

struct AppConfig {
    std::wstring videoPath;
    bool pauseOnBattery = true;
    bool pauseWhenOccluded = true;
    bool pauseOnBatterySaver = true;
    bool autoStart = false;
    int fpsCap = 24;
    FitMode fitMode = FitMode::Cover;
};

AppConfig DefaultConfig();
bool IsAllowedFps(int fps);
AppConfig SanitizeConfig(AppConfig config);

// Missing files return defaults with true. Malformed keys fall back to defaults individually.
// Save is atomic (temporary file + replacement) and creates parent directories.
bool LoadConfig(const std::wstring& path, AppConfig* out);
bool SaveConfig(const std::wstring& path, const AppConfig& config);

}  // namespace lw
