#include "core/config.h"

#include <windows.h>

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <string>
#include <string_view>
#include <vector>

namespace lw {
namespace {

std::string WideToUtf8(const std::wstring& text) {
    if (text.empty()) return {};
    const int needed = WideCharToMultiByte(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), nullptr, 0, nullptr, nullptr);
    if (needed <= 0) return {};
    std::string out(static_cast<size_t>(needed), '\0');
    WideCharToMultiByte(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), out.data(), needed, nullptr, nullptr);
    return out;
}

std::wstring Utf8ToWide(const std::string& text) {
    if (text.empty()) return {};
    const int needed = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, text.data(), static_cast<int>(text.size()), nullptr, 0);
    if (needed <= 0) return {};
    std::wstring out(static_cast<size_t>(needed), L'\0');
    MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, text.data(), static_cast<int>(text.size()), out.data(), needed);
    return out;
}

std::string TrimAscii(std::string_view s) {
    size_t a = 0;
    size_t b = s.size();
    while (a < b && (s[a] == ' ' || s[a] == '\t' || s[a] == '\r' || s[a] == '\n')) ++a;
    while (b > a && (s[b - 1] == ' ' || s[b - 1] == '\t' || s[b - 1] == '\r' || s[b - 1] == '\n')) --b;
    return std::string(s.substr(a, b - a));
}

bool ParseBool(const std::string& value, bool* out) {
    if (value == "1" || value == "true" || value == "yes" || value == "on") {
        *out = true;
        return true;
    }
    if (value == "0" || value == "false" || value == "no" || value == "off") {
        *out = false;
        return true;
    }
    return false;
}

bool ParseInt(const std::string& value, int* out) {
    if (value.empty()) return false;
    wchar_t* end = nullptr;
    const std::wstring wide = Utf8ToWide(value);
    if (wide.empty()) return false;
    const long n = wcstol(wide.c_str(), &end, 10);
    if (end == wide.c_str() || *end != L'\0') return false;
    *out = static_cast<int>(n);
    return true;
}

const char* FitModeToConfigString(FitMode mode) {
    switch (mode) {
        case FitMode::Contain: return "contain";
        case FitMode::Center: return "center";
        case FitMode::Cover:
        default: return "cover";
    }
}

}  // namespace

AppConfig DefaultConfig() {
    return {};
}

bool IsAllowedFps(int fps) {
    return fps == 15 || fps == 24 || fps == 30 || fps == 60;
}

AppConfig SanitizeConfig(AppConfig config) {
    if (!IsAllowedFps(config.fpsCap)) config.fpsCap = 24;
    if (config.fitMode != FitMode::Cover && config.fitMode != FitMode::Contain && config.fitMode != FitMode::Center) {
        config.fitMode = FitMode::Cover;
    }
    return config;
}

bool LoadConfig(const std::wstring& path, AppConfig* out) {
    if (!out) return false;
    AppConfig config = DefaultConfig();
    std::error_code ec;
    if (!std::filesystem::exists(path, ec)) {
        *out = config;
        return true;
    }
    std::ifstream file(std::filesystem::path(path), std::ios::binary);
    if (!file) {
        *out = config;
        return false;
    }
    std::string line;
    bool firstLine = true;
    while (std::getline(file, line)) {
        if (firstLine) {
            firstLine = false;
            if (line.size() >= 3 && static_cast<unsigned char>(line[0]) == 0xEF &&
                static_cast<unsigned char>(line[1]) == 0xBB && static_cast<unsigned char>(line[2]) == 0xBF) {
                line.erase(0, 3);
            }
        }
        if (!line.empty() && line.back() == '\r') line.pop_back();
        const size_t eq = line.find('=');
        if (eq == std::string::npos) continue;
        const std::string key = TrimAscii(std::string_view(line).substr(0, eq));
        const std::string rawValue = line.substr(eq + 1);
        const std::string value = TrimAscii(rawValue);
        if (key == "video_path") {
            const std::wstring decoded = Utf8ToWide(rawValue);
            if (decoded.empty() && !rawValue.empty()) continue;
            config.videoPath = decoded;
        } else if (key == "pause_on_battery") {
            bool b = false;
            if (ParseBool(value, &b)) config.pauseOnBattery = b;
        } else if (key == "pause_when_occluded") {
            bool b = false;
            if (ParseBool(value, &b)) config.pauseWhenOccluded = b;
        } else if (key == "pause_on_battery_saver") {
            bool b = false;
            if (ParseBool(value, &b)) config.pauseOnBatterySaver = b;
        } else if (key == "auto_start") {
            bool b = false;
            if (ParseBool(value, &b)) config.autoStart = b;
        } else if (key == "fps_cap") {
            int n = 0;
            if (ParseInt(value, &n) && IsAllowedFps(n)) config.fpsCap = n;
        } else if (key == "fit_mode") {
            if (value == "cover") config.fitMode = FitMode::Cover;
            else if (value == "contain") config.fitMode = FitMode::Contain;
            else if (value == "center") config.fitMode = FitMode::Center;
        }
    }
    *out = SanitizeConfig(config);
    return true;
}

bool SaveConfig(const std::wstring& path, const AppConfig& configIn) {
    const AppConfig config = SanitizeConfig(configIn);
    const std::filesystem::path target(path);
    const std::filesystem::path parent = target.parent_path();
    std::error_code ec;
    if (!parent.empty()) {
        std::filesystem::create_directories(parent, ec);
        if (ec) return false;
    }
    const std::filesystem::path temp = target.wstring() + L".tmp";
    std::string text;
    text += "version=1\n";
    text += "video_path=" + WideToUtf8(config.videoPath) + "\n";
    text += std::string("pause_on_battery=") + (config.pauseOnBattery ? "1" : "0") + "\n";
    text += std::string("pause_when_occluded=") + (config.pauseWhenOccluded ? "1" : "0") + "\n";
    text += std::string("pause_on_battery_saver=") + (config.pauseOnBatterySaver ? "1" : "0") + "\n";
    text += std::string("auto_start=") + (config.autoStart ? "1" : "0") + "\n";
    text += "fps_cap=" + std::to_string(config.fpsCap) + "\n";
    text += std::string("fit_mode=") + FitModeToConfigString(config.fitMode) + "\n";

    {
        std::ofstream file(temp, std::ios::binary | std::ios::trunc);
        if (!file) return false;
        file.write(text.data(), static_cast<std::streamsize>(text.size()));
        file.flush();
        if (!file) return false;
    }
    if (!MoveFileExW(temp.c_str(), target.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
        DeleteFileW(temp.c_str());
        return false;
    }
    return true;
}

}  // namespace lw
