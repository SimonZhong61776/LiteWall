#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>

#include "core/config.h"
#include "core/geometry.h"
#include "core/pacing.h"
#include "core/scheduler.h"

namespace {
int g_checks = 0;
int g_failures = 0;

void ReportCheck(bool ok, const char* expr, int line) {
    ++g_checks;
    if (!ok) {
        ++g_failures;
        std::cerr << "[FAIL] line " << line << ": " << expr << "\n";
    }
}

#define CHECK(expr) ReportCheck(static_cast<bool>(expr), #expr, __LINE__)
#define CHECK_NEAR(a, b, eps) \
    ReportCheck(std::fabs(static_cast<double>(a) - static_cast<double>(b)) <= (eps), #a " ~= " #b, __LINE__)

void TestGeometryCover() {
    using namespace lw;
    // 16:9 video on a 4:3 screen: crop left/right, fill the whole destination.
    auto r = ComputeVideoRects(1920, 1080, 1024, 768, FitMode::Cover);
    CHECK(r.src.y == 0 && r.src.h == 1080);
    CHECK(r.src.x == 240 && r.src.w == 1440);
    CHECK(r.dest.x == 0 && r.dest.y == 0 && r.dest.w == 1024 && r.dest.h == 768);

    // Portrait video on a landscape screen: crop top/bottom.
    auto p = ComputeVideoRects(1080, 1920, 1920, 1080, FitMode::Cover);
    CHECK(p.src.x == 0 && p.src.w == 1080);
    CHECK(p.src.h == 608 && p.src.y == 656);
    CHECK(p.dest.w == 1920 && p.dest.h == 1080);
}

void TestGeometryContain() {
    using namespace lw;
    auto r = ComputeVideoRects(1920, 1080, 1024, 768, FitMode::Contain);
    CHECK(r.src.x == 0 && r.src.y == 0 && r.src.w == 1920 && r.src.h == 1080);
    CHECK(r.dest.x == 0 && r.dest.y == 96 && r.dest.w == 1024 && r.dest.h == 576);

    auto p = ComputeVideoRects(1080, 1920, 1920, 1080, FitMode::Contain);
    CHECK(p.src.x == 0 && p.src.y == 0 && p.src.w == 1080 && p.src.h == 1920);
    CHECK(p.dest.x == 656 && p.dest.y == 0 && p.dest.w == 608 && p.dest.h == 1080);
}

void TestGeometryEdges() {
    using namespace lw;
    auto same = ComputeVideoRects(1280, 720, 1280, 720, FitMode::Cover);
    CHECK(same.src.x == 0 && same.src.y == 0 && same.src.w == 1280 && same.src.h == 720);
    CHECK(same.dest.x == 0 && same.dest.y == 0 && same.dest.w == 1280 && same.dest.h == 720);

    auto safe = ComputeVideoRects(0, 720, 1280, 720, FitMode::Cover);
    CHECK(safe.src.w > 0 && safe.src.h > 0);
    CHECK(safe.dest.x == 0 && safe.dest.y == 0 && safe.dest.w == 1280 && safe.dest.h == 720);

    auto tiny = ComputeVideoRects(100, 100, 333, 777, FitMode::Contain);
    CHECK(tiny.dest.x >= 0 && tiny.dest.y >= 0 && tiny.dest.w > 0 && tiny.dest.h > 0);
    CHECK(tiny.dest.x + tiny.dest.w <= 333 && tiny.dest.y + tiny.dest.h <= 777);
}

void TestGeometryCenter() {
    using namespace lw;
    // Smaller than the desktop: original pixel size, centered, no upscaling.
    auto small = ComputeVideoRects(640, 360, 1920, 1080, FitMode::Center);
    CHECK(small.src.x == 0 && small.src.y == 0 && small.src.w == 640 && small.src.h == 360);
    CHECK(small.dest.x == 640 && small.dest.y == 360 && small.dest.w == 640 && small.dest.h == 360);

    // Larger on both axes: crop a centered native-size window, never scale down.
    auto large = ComputeVideoRects(3840, 2160, 1920, 1080, FitMode::Center);
    CHECK(large.src.x == 960 && large.src.y == 540 && large.src.w == 1920 && large.src.h == 1080);
    CHECK(large.dest.x == 0 && large.dest.y == 0 && large.dest.w == 1920 && large.dest.h == 1080);

    // Taller than the desktop: keep native width, crop top/bottom, center horizontally.
    auto tall = ComputeVideoRects(1280, 2160, 1920, 1080, FitMode::Center);
    CHECK(tall.src.x == 0 && tall.src.y == 540 && tall.src.w == 1280 && tall.src.h == 1080);
    CHECK(tall.dest.x == 320 && tall.dest.y == 0 && tall.dest.w == 1280 && tall.dest.h == 1080);

    // Wider than the desktop but shorter: crop sides, center vertically with black bars.
    auto wide = ComputeVideoRects(3000, 500, 1920, 1080, FitMode::Center);
    CHECK(wide.src.x == 540 && wide.src.y == 0 && wide.src.w == 1920 && wide.src.h == 500);
    CHECK(wide.dest.x == 0 && wide.dest.y == 290 && wide.dest.w == 1920 && wide.dest.h == 500);

    // Odd sizes stay inside both surfaces and keep the NV12 source crop even-aligned.
    auto odd = ComputeVideoRects(641, 361, 1000, 1000, FitMode::Center);
    CHECK((odd.src.w & 1) == 0 && (odd.src.h & 1) == 0 && (odd.src.x & 1) == 0 && (odd.src.y & 1) == 0);
    CHECK(odd.src.x >= 0 && odd.src.y >= 0 && odd.src.x + odd.src.w <= 641 && odd.src.y + odd.src.h <= 361);
    CHECK(odd.dest.x == 180 && odd.dest.y == 320 && odd.dest.w == 640 && odd.dest.h == 360);
}

void TestRenderPlanSmallVideo() {
    using namespace lw;
    // 720p source on a 2560x1600 desktop: the composition buffer stays at native video size.
    auto cover = ComputeRenderPlan(1280, 720, 2560, 1600, FitMode::Cover);
    CHECK(cover.bufferWidth == 1280 && cover.bufferHeight == 720);
    CHECK(cover.source.x == 0 && cover.source.y == 0 && cover.source.w == 1280 && cover.source.h == 720);
    CHECK_NEAR(cover.scale, 1600.0 / 720.0, 1e-4);
    CHECK_NEAR(cover.offsetY, 0.0, 1e-3);
    CHECK_NEAR(cover.offsetX, (2560.0 - 1280.0 * (1600.0 / 720.0)) * 0.5, 1e-2);
    CHECK(cover.offsetX < 0.0);  // scaled beyond both sides, center-cropped by the window

    auto contain = ComputeRenderPlan(1280, 720, 2560, 1600, FitMode::Contain);
    CHECK(contain.bufferWidth == 1280 && contain.bufferHeight == 720);
    CHECK_NEAR(contain.scale, 2.0, 1e-5);
    CHECK_NEAR(contain.offsetX, 0.0, 1e-3);
    CHECK_NEAR(contain.offsetY, 80.0, 1e-3);

    auto center = ComputeRenderPlan(1280, 720, 2560, 1600, FitMode::Center);
    CHECK(center.bufferWidth == 1280 && center.bufferHeight == 720);
    CHECK(center.source.x == 0 && center.source.y == 0 && center.source.w == 1280 && center.source.h == 720);
    CHECK_NEAR(center.scale, 1.0, 1e-6);
    CHECK_NEAR(center.offsetX, 640.0, 1e-3);
    CHECK_NEAR(center.offsetY, 440.0, 1e-3);

    // Memory proof for the default cover mode: 2 buffers are 7.4 MB instead of 32.8 MB.
    const double oldBytes = 2.0 * 2560.0 * 1600.0 * 4.0;
    const double newBytes = 2.0 * cover.bufferWidth * cover.bufferHeight * 4.0;
    CHECK(newBytes < oldBytes * 0.25);
}

void TestRenderPlanLargeVideo() {
    using namespace lw;
    // 4K source is capped to the largest same-aspect buffer that fits inside the desktop.
    auto cover = ComputeRenderPlan(3840, 2160, 2560, 1600, FitMode::Cover);
    CHECK(cover.bufferWidth == 2560 && cover.bufferHeight == 1440);
    CHECK(cover.source.w == 3840 && cover.source.h == 2160);
    CHECK_NEAR(cover.scale, 1600.0 / 1440.0, 1e-5);
    CHECK_NEAR(cover.offsetX, (2560.0 - 2560.0 * (1600.0 / 1440.0)) * 0.5, 1e-2);
    CHECK(cover.offsetX < 0.0);
    CHECK_NEAR(cover.offsetY, 0.0, 1e-2);

    auto contain = ComputeRenderPlan(3840, 2160, 2560, 1600, FitMode::Contain);
    CHECK(contain.bufferWidth == 2560 && contain.bufferHeight == 1440);
    CHECK_NEAR(contain.scale, 1.0, 1e-5);
    CHECK_NEAR(contain.offsetX, 0.0, 1e-2);
    CHECK_NEAR(contain.offsetY, 80.0, 1e-2);

    auto center = ComputeRenderPlan(3840, 2160, 2560, 1600, FitMode::Center);
    CHECK(center.bufferWidth == 2560 && center.bufferHeight == 1600);
    CHECK(center.source.x == 640 && center.source.y == 280 && center.source.w == 2560 && center.source.h == 1600);
    CHECK_NEAR(center.scale, 1.0, 1e-6);
    CHECK_NEAR(center.offsetX, 0.0, 1e-3);
    CHECK_NEAR(center.offsetY, 0.0, 1e-3);

    // Wider but shorter than the screen: center-crop only the sides, keep native height.
    auto wide = ComputeRenderPlan(3000, 500, 1920, 1080, FitMode::Center);
    CHECK(wide.bufferWidth == 1920 && wide.bufferHeight == 500);
    CHECK(wide.source.x == 540 && wide.source.y == 0 && wide.source.w == 1920 && wide.source.h == 500);
    CHECK_NEAR(wide.scale, 1.0, 1e-6);
    CHECK_NEAR(wide.offsetX, 0.0, 1e-3);
    CHECK_NEAR(wide.offsetY, 290.0, 1e-3);
}

void TestRenderPlanPortraitAndOdd() {
    using namespace lw;
    // Portrait 1080x1920 capped inside a 2560x1600 desktop: 900x1600 buffer, even aligned.
    auto cover = ComputeRenderPlan(1080, 1920, 2560, 1600, FitMode::Cover);
    CHECK(cover.bufferWidth == 900 && cover.bufferHeight == 1600);
    CHECK((cover.bufferWidth & 1) == 0 && (cover.bufferHeight & 1) == 0);
    CHECK(cover.scale >= 2560.0f / 900.0f - 1e-3f);
    CHECK(cover.offsetX <= 0.01f && cover.offsetX >= -0.05f);
    CHECK(cover.offsetY < 0.0f);

    // Odd video/screen sizes keep the buffer even and all visual extents inside the window when contained.
    auto contain = ComputeRenderPlan(1081, 1921, 2560, 1600, FitMode::Contain);
    CHECK((contain.bufferWidth & 1) == 0 && (contain.bufferHeight & 1) == 0);
    CHECK(contain.offsetX >= 0.0f && contain.offsetY >= 0.0f);
    CHECK(contain.bufferWidth * contain.scale <= 2560.0f + 0.5f);
    CHECK(contain.bufferHeight * contain.scale <= 1600.0f + 0.5f);

    auto center = ComputeRenderPlan(641, 361, 1000, 1000, FitMode::Center);
    CHECK(center.bufferWidth == 640 && center.bufferHeight == 360);
    CHECK(center.source.x == 0 && center.source.y == 0 && center.source.w == 640 && center.source.h == 360);
    CHECK_NEAR(center.offsetX, 180.0, 1e-3);
    CHECK_NEAR(center.offsetY, 320.0, 1e-3);
}

void TestSchedulerBasics() {
    using namespace lw;
    PowerInputs in;  // plugged in, display on, active, desktop visible
    PowerPolicy policy;
    auto d = DecidePlayback(in, policy);
    CHECK(d.shouldPlay && d.reason == PauseReason::None);

    in.hasVideo = false;
    d = DecidePlayback(in, policy);
    CHECK(!d.shouldPlay && d.reason == PauseReason::NoVideo);

    in = {}; in.userPaused = true;
    d = DecidePlayback(in, policy);
    CHECK(!d.shouldPlay && d.reason == PauseReason::Manual);

    in = {}; in.suspended = true; in.userPaused = true;
    d = DecidePlayback(in, policy);
    CHECK(!d.shouldPlay && d.reason == PauseReason::Suspended);

    in = {}; in.locked = true;
    d = DecidePlayback(in, policy);
    CHECK(!d.shouldPlay && d.reason == PauseReason::Locked);

    in = {}; in.displayOn = false;
    d = DecidePlayback(in, policy);
    CHECK(!d.shouldPlay && d.reason == PauseReason::DisplayOff);
}

void TestSchedulerPowerPolicy() {
    using namespace lw;
    PowerPolicy policy;
    PowerInputs in;
    in.pluggedIn = false;
    auto d = DecidePlayback(in, policy);
    CHECK(!d.shouldPlay && d.reason == PauseReason::Battery);

    policy.pauseOnBattery = false;
    d = DecidePlayback(in, policy);
    CHECK(d.shouldPlay && d.reason == PauseReason::None);

    in.batterySaver = true;
    d = DecidePlayback(in, policy);
    CHECK(!d.shouldPlay && d.reason == PauseReason::BatterySaver);

    policy.pauseOnBatterySaver = false;
    d = DecidePlayback(in, policy);
    CHECK(d.shouldPlay);

    in.pluggedIn = true;
    in.batterySaver = false;
    in.occluded = true;
    d = DecidePlayback(in, policy);
    CHECK(!d.shouldPlay && d.reason == PauseReason::Occluded);

    policy.pauseWhenOccluded = false;
    d = DecidePlayback(in, policy);
    CHECK(d.shouldPlay);

    in.occluded = false;
    in.sessionActive = false;
    d = DecidePlayback(in, policy);
    CHECK(!d.shouldPlay && d.reason == PauseReason::Locked);
}

void TestPacingBasics() {
    using namespace lw;
    PacingState s;
    auto p = PlanFrame(100.0, 90.0, s, 40.0);
    CHECK(p.accept && p.dueMs == 100.0);
    AcceptFrame(s, 100.0, 40.0);
    CHECK(s.hasSlot);
    CHECK_NEAR(s.nextSlotMs, 140.0, 1e-9);

    auto late = PlanFrame(125.0, 110.0, s, 40.0);
    CHECK(!late.accept);  // not eligible yet

    auto due = PlanFrame(190.0, 200.0, s, 40.0);
    CHECK(due.accept);
    CHECK_NEAR(due.dueMs, 200.0, 1e-9);
    AcceptFrame(s, 190.0, 40.0);
    CHECK_NEAR(s.nextSlotMs, 220.0, 1e-9);

    ResetPacing(s);
    CHECK(!s.hasSlot);
    auto again = PlanFrame(10.0, 10.0, s, 40.0);
    CHECK(again.accept);
}

void TestPacingCapAt24From60() {
    using namespace lw;
    PacingState s;
    const double interval = 1000.0 / 24.0;
    int accepted = 0;
    for (int i = 0; i < 360; ++i) {
        double target = i * 1000.0 / 60.0;
        auto p = PlanFrame(target, target, s, interval);
        if (!p.accept) continue;
        CHECK(p.dueMs >= target - 0.01);
        AcceptFrame(s, target, interval);
        ++accepted;
    }
    CHECK(accepted >= 141 && accepted <= 146);  // 6 seconds at ~24 fps
}

void TestPacingCapAt24From30() {
    using namespace lw;
    PacingState s;
    const double interval = 1000.0 / 24.0;
    int accepted = 0;
    for (int i = 0; i < 120; ++i) {
        double target = i * 1000.0 / 30.0;
        auto p = PlanFrame(target, target, s, interval);
        if (!p.accept) continue;
        AcceptFrame(s, target, interval);
        ++accepted;
    }
    CHECK(accepted >= 94 && accepted <= 98);  // 4 seconds at ~24 fps
}

void TestPacingAtOrBelowCap() {
    using namespace lw;
    PacingState s;
    const double interval = 1000.0 / 24.0;
    int accepted = 0;
    for (int i = 0; i < 72; ++i) {
        double target = i * 1000.0 / 24.0;
        auto p = PlanFrame(target, target, s, interval);
        if (p.accept) {
            AcceptFrame(s, target, interval);
            ++accepted;
        }
    }
    CHECK(accepted == 72);

    PacingState unlimited;
    for (int i = 0; i < 60; ++i) {
        double target = i * 1000.0 / 60.0;
        if (PlanFrame(target, target, unlimited, 0.0).accept) AcceptFrame(unlimited, target, 0.0);
    }
    CHECK(!unlimited.hasSlot);
}

void TestPacingSlowerThanCap() {
    using namespace lw;
    PacingState s;
    const double interval = 1000.0 / 24.0;  // cap is higher than the 15 fps source
    int accepted = 0;
    for (int i = 0; i < 45; ++i) {
        double target = i * 1000.0 / 15.0;
        auto p = PlanFrame(target, target, s, interval);
        if (p.accept) {
            AcceptFrame(s, target, interval);
            ++accepted;
        }
    }
    CHECK(accepted == 45);
}

void TestPacingKeepsSourceTimestampWhenCapIsHigher() {
    using namespace lw;
    PacingState s;
    const double capInterval = 1000.0 / 60.0;
    const double sourceInterval = 1000.0 / 24.0;
    auto first = PlanFrame(0.0, 0.0, s, capInterval);
    CHECK(first.accept);
    CHECK_NEAR(first.dueMs, 0.0, 1e-9);
    AcceptFrame(s, 0.0, capInterval);
    // The decoder returns the next sample almost immediately, but a 60 FPS cap must not make
    // a 24 FPS source play early: its presentation time stays anchored to its timestamp.
    auto second = PlanFrame(sourceInterval, 1.0, s, capInterval);
    CHECK(second.accept);
    CHECK_NEAR(second.dueMs, sourceInterval, 1e-6);
    AcceptFrame(s, sourceInterval, capInterval);
    auto third = PlanFrame(sourceInterval * 2.0, 2.0, s, capInterval);
    CHECK(third.accept);
    CHECK_NEAR(third.dueMs, sourceInterval * 2.0, 1e-6);
}

void TestTimelineResyncThreshold() {
    using namespace lw;
    CHECK(!ShouldResyncAfterStall(79.0, 1000.0 / 60.0));
    CHECK(ShouldResyncAfterStall(100.0, 1000.0 / 60.0));
    CHECK(!ShouldResyncAfterStall(120.0, 1000.0 / 15.0));
    CHECK(ShouldResyncAfterStall(140.0, 1000.0 / 15.0));
}

void TestConfigDefaults() {
    using namespace lw;
    auto c = DefaultConfig();
    CHECK(c.videoPath.empty());
    CHECK(c.pauseOnBattery);
    CHECK(c.pauseWhenOccluded);
    CHECK(c.pauseOnBatterySaver);
    CHECK(!c.autoStart);
    CHECK(c.fpsCap == 24);
    CHECK(c.fitMode == FitMode::Cover);
}

void TestConfigRoundTrip() {
    using namespace lw;
    auto dir = std::filesystem::current_path() / L"build_test" / L"tmp" / L"roundtrip";
    std::error_code ec;
    std::filesystem::remove_all(dir, ec);
    const auto path = (dir / L"nested" / L"settings.ini").wstring();

    AppConfig c;
    c.videoPath = L"D:\\视频 收藏\\夜晚 = 很美的风景 & 极光.mp4";
    c.pauseOnBattery = false;
    c.pauseWhenOccluded = false;
    c.pauseOnBatterySaver = false;
    c.autoStart = true;
    c.fpsCap = 30;
    c.fitMode = FitMode::Contain;
    CHECK(SaveConfig(path, c));
    CHECK(std::filesystem::exists(path));

    AppConfig loaded;
    CHECK(LoadConfig(path, &loaded));
    CHECK(loaded.videoPath == c.videoPath);
    CHECK(loaded.pauseOnBattery == c.pauseOnBattery);
    CHECK(loaded.pauseWhenOccluded == c.pauseWhenOccluded);
    CHECK(loaded.pauseOnBatterySaver == c.pauseOnBatterySaver);
    CHECK(loaded.autoStart == c.autoStart);
    CHECK(loaded.fpsCap == c.fpsCap);
    CHECK(loaded.fitMode == c.fitMode);

    // Saving a shorter value must overwrite the previous configuration.
    AppConfig second = DefaultConfig();
    second.videoPath = L"C:\\wall.mp4";
    CHECK(SaveConfig(path, second));
    CHECK(LoadConfig(path, &loaded));
    CHECK(loaded.videoPath == second.videoPath);
    CHECK(loaded.fpsCap == 24);
    CHECK(loaded.autoStart == false);
}

void TestConfigFallback() {
    using namespace lw;
    auto dir = std::filesystem::current_path() / L"build_test" / L"tmp" / L"fallback";
    std::error_code ec;
    std::filesystem::create_directories(dir, ec);
    const auto path = (dir / L"bad.ini").wstring();
    {
        std::ofstream f(std::filesystem::path(path), std::ios::binary | std::ios::trunc);
        f << "\xEF\xBB\xBFversion=1\r\n"
             "video_path=C:\\a b\\loop.mp4\r\n"
             "pause_on_battery=maybe\r\n"
             "fps_cap=999\r\n"
             "fit_mode=stretch\r\n"
             "auto_start=1\r\n"
             "unknown_key=hello\r\n"
             "garbage line\r\n";
    }
    AppConfig c;
    CHECK(LoadConfig(path, &c));
    CHECK(c.videoPath == L"C:\\a b\\loop.mp4");
    CHECK(c.pauseOnBattery == true);   // malformed -> default
    CHECK(c.fpsCap == 24);             // disallowed -> default
    CHECK(c.fitMode == FitMode::Cover);
    CHECK(c.autoStart == true);

    AppConfig missing;
    CHECK(LoadConfig((dir / L"does-not-exist.ini").wstring(), &missing));
    CHECK(missing.videoPath.empty());
    CHECK(missing.fpsCap == 24);

    CHECK(!IsAllowedFps(0));
    CHECK(!IsAllowedFps(25));
    CHECK(IsAllowedFps(15) && IsAllowedFps(24) && IsAllowedFps(30) && IsAllowedFps(60));
}

void TestConfigCenterMode() {
    using namespace lw;
    auto dir = std::filesystem::current_path() / L"build_test" / L"tmp" / L"center";
    const auto path = (dir / L"settings.ini").wstring();
    AppConfig c = DefaultConfig();
    c.videoPath = L"C:\\videos\\center.mp4";
    c.fitMode = FitMode::Center;
    CHECK(SaveConfig(path, c));
    AppConfig loaded;
    CHECK(LoadConfig(path, &loaded));
    CHECK(loaded.fitMode == FitMode::Center);
    CHECK(SanitizeConfig(loaded).fitMode == FitMode::Center);
}

}  // namespace

int main() {
    TestGeometryCover();
    TestGeometryContain();
    TestGeometryEdges();
    TestGeometryCenter();
    TestRenderPlanSmallVideo();
    TestRenderPlanLargeVideo();
    TestRenderPlanPortraitAndOdd();
    TestSchedulerBasics();
    TestSchedulerPowerPolicy();
    TestPacingBasics();
    TestPacingCapAt24From60();
    TestPacingCapAt24From30();
    TestPacingAtOrBelowCap();
    TestPacingSlowerThanCap();
    TestPacingKeepsSourceTimestampWhenCapIsHigher();
    TestTimelineResyncThreshold();
    TestConfigDefaults();
    TestConfigRoundTrip();
    TestConfigFallback();
    TestConfigCenterMode();

    if (g_failures == 0) {
        std::cout << "PASS: " << g_checks << " checks\n";
        return EXIT_SUCCESS;
    }
    std::cerr << "FAIL: " << g_failures << " of " << g_checks << " checks failed\n";
    return EXIT_FAILURE;
}
