#include "pch.h"
#include "settings_window.h"

#include "app.h"
#include "core/config.h"
#include "resource.h"
#include "util.h"
#include "wallpaper_engine.h"

#include <cmath>
#include <cstdio>

namespace lw {
namespace {

constexpr float kWinW = 520.0f;
constexpr float kWinH = 700.0f;
constexpr UINT kMsgThumbReady = WM_APP + 15;
ULONG_PTR g_gdiplusToken = 0;

void EnsureGdiplusStarted() {
    if (g_gdiplusToken != 0) return;
    Gdiplus::GdiplusStartupInput input;
    Gdiplus::GdiplusStartup(&g_gdiplusToken, &input, nullptr);
}

struct DipRect {
    float x = 0, y = 0, w = 0, h = 0;
    bool Contains(float px, float py) const { return px >= x && py >= y && px < x + w && py < y + h; }
};

namespace Rects {
constexpr DipRect kClose{458, 25, 34, 32};
constexpr DipRect kMinimize{416, 25, 34, 32};
constexpr DipRect kChoose{28, 282, 212, 46};
constexpr DipRect kPause{248, 282, 116, 46};
constexpr DipRect kRestore{372, 282, 120, 46};
constexpr DipRect kBatteryRow{28, 372, 464, 48};
constexpr DipRect kOccludedRow{28, 420, 464, 48};
constexpr DipRect kAutoStartRow{28, 592, 464, 58};
constexpr DipRect kFpsCell[4] = {{331, 477, 33, 34}, {366, 477, 33, 34}, {401, 477, 33, 34}, {436, 477, 33, 34}};
constexpr DipRect kFitCover{303, 526, 62, 36};
constexpr DipRect kFitContain{367, 526, 62, 36};
constexpr DipRect kFitCenter{431, 526, 38, 36};
}  // namespace Rects

Gdiplus::Color Hex(unsigned int color, BYTE alpha = 255) {
    return Gdiplus::Color(alpha, static_cast<BYTE>((color >> 16) & 0xFF), static_cast<BYTE>((color >> 8) & 0xFF), static_cast<BYTE>(color & 0xFF));
}

void AddRoundRect(Gdiplus::GraphicsPath& path, float x, float y, float w, float h, float radius) {
    const float r = std::min({radius, w * 0.5f, h * 0.5f});
    const float d = r * 2.0f;
    path.AddArc(x, y, d, d, 180.0f, 90.0f);
    path.AddArc(x + w - d, y, d, d, 270.0f, 90.0f);
    path.AddArc(x + w - d, y + h - d, d, d, 0.0f, 90.0f);
    path.AddArc(x, y + h - d, d, d, 90.0f, 90.0f);
    path.CloseFigure();
}

void FillRoundRect(Gdiplus::Graphics& g, float x, float y, float w, float h, float radius, Gdiplus::Brush& brush) {
    Gdiplus::GraphicsPath path;
    AddRoundRect(path, x, y, w, h, radius);
    g.FillPath(&brush, &path);
}

void StrokeRoundRect(Gdiplus::Graphics& g, float x, float y, float w, float h, float radius, const Gdiplus::Color& color, float width = 1.0f) {
    Gdiplus::GraphicsPath path;
    AddRoundRect(path, x, y, w, h, radius);
    Gdiplus::Pen pen(color, width);
    g.DrawPath(&pen, &path);
}

void DrawLabel(Gdiplus::Graphics& g, const std::wstring& text, float x, float y, float w, float h, float pixelSize,
               INT style, const Gdiplus::Color& color, Gdiplus::StringAlignment align = Gdiplus::StringAlignmentNear,
               bool ellipsis = false, bool verticallyCentered = true) {
    if (text.empty()) return;
    Gdiplus::Font font(L"Microsoft YaHei UI", pixelSize, style, Gdiplus::UnitPixel);
    Gdiplus::StringFormat format;
    format.SetAlignment(align);
    format.SetLineAlignment(verticallyCentered ? Gdiplus::StringAlignmentCenter : Gdiplus::StringAlignmentNear);
    format.SetFormatFlags(Gdiplus::StringFormatFlagsNoWrap | Gdiplus::StringFormatFlagsMeasureTrailingSpaces);
    if (ellipsis) format.SetTrimming(Gdiplus::StringTrimmingEllipsisCharacter);
    Gdiplus::SolidBrush brush(color);
    Gdiplus::RectF rect(x, y, std::max(1.0f, w), std::max(1.0f, h));
    g.DrawString(text.c_str(), static_cast<INT>(text.size()), &font, rect, &format, &brush);
}

float MeasureLabel(Gdiplus::Graphics& g, const std::wstring& text, float pixelSize, INT style = Gdiplus::FontStyleRegular) {
    Gdiplus::Font font(L"Microsoft YaHei UI", pixelSize, style, Gdiplus::UnitPixel);
    Gdiplus::StringFormat format;
    format.SetFormatFlags(Gdiplus::StringFormatFlagsNoWrap | Gdiplus::StringFormatFlagsMeasureTrailingSpaces);
    Gdiplus::RectF bounds;
    g.MeasureString(text.c_str(), static_cast<INT>(text.size()), &font, Gdiplus::PointF(0, 0), &format, &bounds);
    return bounds.Width;
}

void DrawToggle(Gdiplus::Graphics& g, float x, float y, bool on, bool hovered) {
    const Gdiplus::Color track = on ? (hovered ? Hex(0x0B6B63) : Hex(0x0F766E)) : (hovered ? Hex(0xC1D0CA) : Hex(0xCCD8D3));
    Gdiplus::SolidBrush trackBrush(track);
    FillRoundRect(g, x, y, 40.0f, 24.0f, 12.0f, trackBrush);
    const float knobX = on ? x + 19.0f : x + 3.0f;
    Gdiplus::SolidBrush shadow(Gdiplus::Color(36, 13, 46, 40));
    g.FillEllipse(&shadow, knobX, y + 4.2f, 18.0f, 18.0f);
    Gdiplus::SolidBrush knob(Gdiplus::Color(255, 255, 255, 255));
    g.FillEllipse(&knob, knobX, y + 3.0f, 18.0f, 18.0f);
}

void DrawChevronIcon(Gdiplus::Graphics& g, float cx, float cy, const Gdiplus::Color& color, float scale = 1.0f) {
    Gdiplus::Pen pen(color, 1.5f * scale);
    pen.SetStartCap(Gdiplus::LineCapRound);
    pen.SetEndCap(Gdiplus::LineCapRound);
    g.DrawLine(&pen, cx - 3.5f, cy - 5.0f, cx + 2.0f, cy);
    g.DrawLine(&pen, cx + 2.0f, cy, cx - 3.5f, cy + 5.0f);
}

void DrawLogo(Gdiplus::Graphics& g, float x, float y, float size) {
    Gdiplus::RectF rect(x, y, size, size);
    Gdiplus::GraphicsPath clip;
    AddRoundRect(clip, x, y, size, size, size * 0.31f);
    Gdiplus::LinearGradientBrush bg(Gdiplus::PointF(x, y), Gdiplus::PointF(x + size, y + size), Hex(0x13847A), Hex(0x072E2B));
    g.FillPath(&bg, &clip);
    Gdiplus::GraphicsState state = g.Save();
    g.SetClip(&clip, Gdiplus::CombineModeIntersect);
    Gdiplus::Pen halo(Gdiplus::Color(34, 167, 244, 223), size * 0.045f);
    g.DrawEllipse(&halo, x + size * 0.14f, y + size * 0.18f, size * 0.68f, size * 0.68f);
    g.DrawEllipse(&halo, x + size * 0.25f, y + size * 0.29f, size * 0.46f, size * 0.46f);
    Gdiplus::GraphicsPath tri;
    const float d = size * 0.295f;
    const float px = x + size * 0.43f;
    const float py = y + size * 0.50f;
    tri.AddLine(px, py - d, px + d * 1.05f, py);
    tri.AddLine(px + d * 1.05f, py, px, py + d);
    tri.CloseFigure();
    Gdiplus::Pen roundPen(Gdiplus::Color(255, 249, 246, 236), size * 0.075f);
    roundPen.SetLineJoin(Gdiplus::LineJoinRound);
    Gdiplus::SolidBrush cream(Hex(0xF9F6EC));
    g.FillPath(&cream, &tri);
    g.DrawPath(&roundPen, &tri);
    g.Restore(state);
}

void DrawHeroArt(Gdiplus::Graphics& g, float x, float y, float w, float h) {
    // Abstract screen-and-light composition for the empty or thumbnail-less state.
    Gdiplus::SolidBrush glow(Gdiplus::Color(28, 106, 232, 204));
    g.FillEllipse(&glow, x + w * 0.57f, y - h * 0.38f, h * 1.35f, h * 1.35f);
    Gdiplus::SolidBrush glow2(Gdiplus::Color(22, 244, 209, 145));
    g.FillEllipse(&glow2, x + w * 0.10f, y + h * 0.48f, w * 0.52f, w * 0.52f);

    Gdiplus::Pen ring(Gdiplus::Color(42, 172, 243, 221), 1.4f);
    g.DrawEllipse(&ring, x + w * 0.64f, y + h * 0.11f, 138.0f, 138.0f);
    g.DrawEllipse(&ring, x + w * 0.64f + 19.0f, y + h * 0.11f + 19.0f, 100.0f, 100.0f);

    // Wavy horizon lines.
    Gdiplus::Pen wave(Gdiplus::Color(48, 145, 235, 213), 1.3f);
    for (int i = 0; i < 3; ++i) {
        const float yy = y + h * 0.70f + i * 9.0f;
        Gdiplus::GraphicsPath path;
        path.AddBezier(x, yy, x + w * 0.25f, yy - 18.0f + i * 4.0f, x + w * 0.46f, yy + 16.0f - i * 3.0f, x + w * 0.68f, yy - 2.0f + i * 3.0f);
        path.AddBezier(x + w * 0.68f, yy - 2.0f + i * 3.0f, x + w * 0.80f, yy - 11.0f, x + w * 0.91f, yy + 5.0f, x + w, yy - 3.0f);
        g.DrawPath(&wave, &path);
    }

    // Minimal monitor with play glyph.
    const float mx = x + 326.0f;
    const float my = y + 33.0f;
    Gdiplus::SolidBrush panel(Gdiplus::Color(66, 7, 28, 27));
    FillRoundRect(g, mx, my, 112.0f, 72.0f, 12.0f, panel);
    StrokeRoundRect(g, mx, my, 112.0f, 72.0f, 12.0f, Gdiplus::Color(180, 236, 246, 240), 1.7f);
    Gdiplus::Pen stand(Gdiplus::Color(175, 236, 246, 240), 1.8f);
    g.DrawLine(&stand, mx + 41.0f, my + 73.0f, mx + 41.0f, my + 82.0f);
    g.DrawLine(&stand, mx + 71.0f, my + 73.0f, mx + 71.0f, my + 82.0f);
    g.DrawLine(&stand, mx + 28.0f, my + 83.0f, mx + 84.0f, my + 83.0f);
    Gdiplus::GraphicsPath tri;
    tri.AddLine(mx + 46.0f, my + 22.0f, mx + 72.0f, my + 36.0f);
    tri.AddLine(mx + 72.0f, my + 36.0f, mx + 46.0f, my + 50.0f);
    tri.CloseFigure();
    Gdiplus::SolidBrush play(Hex(0xF8F1DD));
    g.FillPath(&play, &tri);
    Gdiplus::Pen triPen(Gdiplus::Color(255, 248, 241, 221), 3.0f);
    triPen.SetLineJoin(Gdiplus::LineJoinRound);
    g.DrawPath(&triPen, &tri);

    Gdiplus::SolidBrush dot(Gdiplus::Color(160, 250, 214, 175));
    g.FillEllipse(&dot, x + w * 0.53f, y + 24.0f, 5.0f, 5.0f);
    g.FillEllipse(&dot, x + w * 0.53f + 12.0f, y + 31.0f, 3.0f, 3.0f);
}

}  // namespace

void ShutdownGdiplusRuntime() {
    if (g_gdiplusToken != 0) {
        Gdiplus::GdiplusShutdown(g_gdiplusToken);
        g_gdiplusToken = 0;
    }
}

SettingsWindow::~SettingsWindow() {
    Destroy();
}

void SettingsWindow::Register(HINSTANCE instance) {
    instance_ = instance;
    static bool registered = false;
    if (registered) return;
    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.style = CS_DROPSHADOW;
    wc.lpfnWndProc = WindowProc;
    wc.hInstance = instance;
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.hIcon = static_cast<HICON>(LoadImageW(instance, MAKEINTRESOURCEW(IDI_APP), IMAGE_ICON,
                                              GetSystemMetrics(SM_CXICON), GetSystemMetrics(SM_CYICON), LR_DEFAULTCOLOR));
    wc.hIconSm = static_cast<HICON>(LoadImageW(instance, MAKEINTRESOURCEW(IDI_APP), IMAGE_ICON,
                                                GetSystemMetrics(SM_CXSMICON), GetSystemMetrics(SM_CYSMICON), LR_DEFAULTCOLOR));
    wc.lpszClassName = L"LiteWall.Settings";
    if (RegisterClassExW(&wc) || GetLastError() == ERROR_CLASS_ALREADY_EXISTS) registered = true;
}

void SettingsWindow::Create() {
    if (hwnd_ && IsWindow(hwnd_)) return;
    EnsureGdiplusStarted();
    UINT dpi = 96;
    using GetDpiForSystemFn = UINT(WINAPI*)();
    if (auto getDpi = reinterpret_cast<GetDpiForSystemFn>(GetProcAddress(GetModuleHandleW(L"user32.dll"), "GetDpiForSystem"))) {
        dpi = getDpi();
    }
    const float initialScale = std::clamp(static_cast<float>(dpi) / 96.0f, 0.6f, 3.0f);
    const int initialW = static_cast<int>(std::lround(kWinW * initialScale));
    const int initialH = static_cast<int>(std::lround(kWinH * initialScale));
    RECT work{};
    SystemParametersInfoW(SPI_GETWORKAREA, 0, &work, 0);
    const int x = work.left + ((work.right - work.left) - initialW) / 2;
    const int y = work.top + ((work.bottom - work.top) - initialH) / 2;
    hwnd_ = CreateWindowExW(WS_EX_APPWINDOW, L"LiteWall.Settings", L"轻幕 · 动态壁纸",
                            WS_POPUP | WS_MINIMIZEBOX | WS_SYSMENU, x, y, initialW, initialH,
                            nullptr, nullptr, instance_, this);
    if (!hwnd_) {
        LogLine(L"SettingsWindow: CreateWindowEx failed err=%lu", GetLastError());
        return;
    }
    // Let DWM round the corners; fall back to a window region on systems without the attribute.
    const int cornerPreference = 2;  // DWMWCP_ROUND
    const HRESULT dcompCorner = DwmSetWindowAttribute(hwnd_, 33 /* DWMWA_WINDOW_CORNER_PREFERENCE */, &cornerPreference, sizeof(cornerPreference));
    (void)dcompCorner;
    DragAcceptFiles(hwnd_, TRUE);
    RecomputeMetrics(false);
    CenterOnPrimaryWorkArea();
}

void SettingsWindow::Destroy() {
    ReleaseThumbnail();
    ReleaseBackbuffer();
    if (hwnd_ && IsWindow(hwnd_)) {
        DestroyWindow(hwnd_);
    }
    hwnd_ = nullptr;
}

void SettingsWindow::ReleaseThumbnail() {
    if (thumbState_) thumbState_->latest.fetch_add(1, std::memory_order_acq_rel);
    delete thumbnail_;
    thumbnail_ = nullptr;
    thumbPath_.clear();
    thumbPendingPath_.clear();
    thumbWidth_ = 0;
    thumbHeight_ = 0;
}

void SettingsWindow::LoadThumbnail() {
    if (!app_ || !hwnd_ || !IsWindow(hwnd_)) return;
    EnsureGdiplusStarted();
    const std::wstring path = app_->PreviewVideoPath();
    const int wantW = max(32, static_cast<int>(std::lround(464.0f * scale_)));
    const int wantH = max(32, static_cast<int>(std::lround(182.0f * scale_)));
    if (!path.empty() && thumbPath_ == path && thumbnail_ && thumbWidth_ == wantW && thumbHeight_ == wantH) return;
    if (!path.empty() && thumbPendingPath_ == path && thumbWidth_ == wantW && thumbHeight_ == wantH) return;
    ReleaseThumbnail();
    if (path.empty() || !FileExists(path)) return;
    thumbPendingPath_ = path;
    thumbWidth_ = wantW;
    thumbHeight_ = wantH;

    // Shell thumbnail extraction can synchronously initialize codecs and take hundreds of
    // milliseconds. Keep it off the UI thread so opening the panel never stalls video pacing.
    const uint64_t requestId = thumbState_->latest.fetch_add(1, std::memory_order_acq_rel) + 1;
    const HWND target = hwnd_;
    auto state = thumbState_;
    std::thread([state, target, path, wantW, wantH, requestId]() {
        const HRESULT coHr = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
        HBITMAP hbitmap = nullptr;
        ComPtr<IShellItemImageFactory> factory;
        HRESULT hr = SHCreateItemFromParsingName(path.c_str(), nullptr, IID_PPV_ARGS(&factory));
        if (SUCCEEDED(hr) && factory) {
            SIZE size{wantW, wantH};
            hr = factory->GetImage(size, SIIGBF_THUMBNAILONLY | SIIGBF_BIGGERSIZEOK, &hbitmap);
        }
        if (FAILED(hr)) {
            LogLine(L"SettingsWindow: async thumbnail failed hr=%ls", HrHex(hr).c_str());
        }
        if (state->latest.load(std::memory_order_acquire) == requestId) {
            if (hbitmap && !PostMessageW(target, kMsgThumbReady, static_cast<WPARAM>(requestId), reinterpret_cast<LPARAM>(hbitmap))) {
                DeleteObject(hbitmap);
            }
        } else if (hbitmap) {
            DeleteObject(hbitmap);
        }
        if (SUCCEEDED(coHr)) CoUninitialize();
    }).detach();
}

void SettingsWindow::OnThumbnailReady(uint64_t requestId, HBITMAP hbitmap) {
    if (!hbitmap) return;
    if (!hwnd_ || !IsWindowVisible(hwnd_) || thumbState_->latest.load(std::memory_order_acquire) != requestId ||
        thumbPendingPath_.empty()) {
        DeleteObject(hbitmap);
        return;
    }
    std::unique_ptr<Gdiplus::Bitmap> source(Gdiplus::Bitmap::FromHBITMAP(hbitmap, nullptr));
    DeleteObject(hbitmap);
    if (!source || source->GetWidth() == 0 || source->GetHeight() == 0) return;
    std::unique_ptr<Gdiplus::Bitmap> copy(source->Clone(0, 0, static_cast<INT>(source->GetWidth()), static_cast<INT>(source->GetHeight()),
                                                         PixelFormat32bppPARGB));
    if (copy) {
        delete thumbnail_;
        thumbnail_ = copy.release();
        thumbPath_ = thumbPendingPath_;
        thumbPendingPath_.clear();
    }
    if (hwnd_ && IsWindowVisible(hwnd_)) InvalidateRect(hwnd_, nullptr, FALSE);
}

void SettingsWindow::ReleaseBackbuffer() {
    if (memDc_) {
        if (oldBitmap_) SelectObject(memDc_, oldBitmap_);
        DeleteDC(memDc_);
        memDc_ = nullptr;
        oldBitmap_ = nullptr;
    }
    if (bitmap_) {
        DeleteObject(bitmap_);
        bitmap_ = nullptr;
    }
    pixelWidth_ = 0;
    pixelHeight_ = 0;
}

void SettingsWindow::EnsureBackbuffer(int width, int height) {
    if (width <= 0 || height <= 0) return;
    if (memDc_ && bitmap_ && pixelWidth_ == width && pixelHeight_ == height) return;
    ReleaseBackbuffer();
    HDC screen = GetDC(nullptr);
    memDc_ = CreateCompatibleDC(screen);
    bitmap_ = CreateCompatibleBitmap(screen, width, height);
    ReleaseDC(nullptr, screen);
    if (memDc_ && bitmap_) oldBitmap_ = static_cast<HBITMAP>(SelectObject(memDc_, bitmap_));
    pixelWidth_ = width;
    pixelHeight_ = height;
}

void SettingsWindow::RecomputeMetrics(bool moveWindow) {
    if (!hwnd_) return;
    dpi_ = 96;
    using GetDpiForWindowFn = UINT(WINAPI*)(HWND);
    if (auto getDpi = reinterpret_cast<GetDpiForWindowFn>(GetProcAddress(GetModuleHandleW(L"user32.dll"), "GetDpiForWindow"))) {
        const UINT value = getDpi(hwnd_);
        if (value >= 72 && value <= 480) dpi_ = value;
    }
    float scale = static_cast<float>(dpi_) / 96.0f;
    RECT work{};
    SystemParametersInfoW(SPI_GETWORKAREA, 0, &work, 0);
    const float workW = static_cast<float>(work.right - work.left);
    const float workH = static_cast<float>(work.bottom - work.top);
    const float fitScale = std::min((workW - 24.0f) / kWinW, (workH - 24.0f) / kWinH);
    scale_ = std::clamp(std::min(scale, fitScale), 0.55f, 3.0f);
    pixelWidth_ = static_cast<int>(std::lround(kWinW * scale_));
    pixelHeight_ = static_cast<int>(std::lround(kWinH * scale_));
    if (moveWindow) {
        const int newW = static_cast<int>(std::lround(kWinW * scale_));
        const int newH = static_cast<int>(std::lround(kWinH * scale_));
        RECT rc{};
        GetWindowRect(hwnd_, &rc);
        const int x = rc.left + ((rc.right - rc.left) - newW) / 2;
        const int y = rc.top + ((rc.bottom - rc.top) - newH) / 2;
        SetWindowPos(hwnd_, nullptr, x, y, newW, newH, SWP_NOZORDER | SWP_NOACTIVATE);
    }
}

void SettingsWindow::CenterOnPrimaryWorkArea() {
    if (!hwnd_) return;
    RECT work{};
    SystemParametersInfoW(SPI_GETWORKAREA, 0, &work, 0);
    const int w = static_cast<int>(std::lround(kWinW * scale_));
    const int h = static_cast<int>(std::lround(kWinH * scale_));
    const int x = work.left + ((work.right - work.left) - w) / 2;
    const int y = work.top + ((work.bottom - work.top) - h) / 2;
    SetWindowPos(hwnd_, nullptr, x, y, w, h, SWP_NOZORDER | SWP_NOACTIVATE);
}

void SettingsWindow::Show() {
    EnsureGdiplusStarted();
    if (!hwnd_ || !IsWindow(hwnd_)) Create();
    if (!hwnd_) return;
    const int wantW = static_cast<int>(std::lround(464.0f * scale_));
    const int wantH = static_cast<int>(std::lround(182.0f * scale_));
    if (thumbPath_ != app_->PreviewVideoPath() || thumbWidth_ != wantW || thumbHeight_ != wantH) {
        LoadThumbnail();
    }
    if (!hasBeenShown_) {
        RecomputeMetrics(false);
        CenterOnPrimaryWorkArea();
        hasBeenShown_ = true;
    }
    if (IsIconic(hwnd_)) ShowWindow(hwnd_, SW_RESTORE);
    else ShowWindow(hwnd_, SW_SHOWNORMAL);
    SetForegroundWindow(hwnd_);
    InvalidateRect(hwnd_, nullptr, FALSE);
}

void SettingsWindow::Hide() {
    if (hwnd_ && IsWindow(hwnd_)) ShowWindow(hwnd_, SW_HIDE);
    // The tray-hidden panel keeps only its small native window; its 125%-scaled backbuffer
    // and video thumbnail are recreated on demand when the user opens it again.
    ReleaseThumbnail();
    ReleaseBackbuffer();
}

void SettingsWindow::OnStateChanged() {
    if (hwnd_ && IsWindow(hwnd_) && IsWindowVisible(hwnd_)) InvalidateRect(hwnd_, nullptr, FALSE);
}

void SettingsWindow::OnVideoChanged() {
    if (!hwnd_ || !IsWindow(hwnd_)) return;
    if (IsWindowVisible(hwnd_)) {
        LoadThumbnail();
        InvalidateRect(hwnd_, nullptr, FALSE);
    } else {
        ReleaseThumbnail();
    }
}

SettingsWindow::Hit SettingsWindow::HitTest(float x, float y) const {
    if (Rects::kClose.Contains(x, y)) return Hit::Close;
    if (Rects::kMinimize.Contains(x, y)) return Hit::Minimize;
    if (x < 410.0f && y < 84.0f) return Hit::Header;
    if (Rects::kChoose.Contains(x, y)) return Hit::ChooseVideo;
    if (Rects::kPause.Contains(x, y)) return Hit::PauseResume;
    if (Rects::kRestore.Contains(x, y)) return Hit::RestoreDesktop;
    if (Rects::kBatteryRow.Contains(x, y)) return Hit::BatteryRow;
    if (Rects::kOccludedRow.Contains(x, y)) return Hit::OccludedRow;
    if (Rects::kAutoStartRow.Contains(x, y)) return Hit::AutoStartRow;
    for (int i = 0; i < 4; ++i) {
        if (Rects::kFpsCell[i].Contains(x, y)) return static_cast<Hit>(static_cast<int>(Hit::Fps15) + i);
    }
    if (Rects::kFitCover.Contains(x, y)) return Hit::FitCover;
    if (Rects::kFitContain.Contains(x, y)) return Hit::FitContain;
    if (Rects::kFitCenter.Contains(x, y)) return Hit::FitCenter;
    return Hit::None;
}

bool SettingsWindow::IsHitDisabled(Hit hit) const {
    const EngineStatus& status = app_->Engine()->Status();
    if (hit == Hit::PauseResume || hit == Hit::RestoreDesktop) return !status.hasVideo;
    return false;
}

bool SettingsWindow::IsInteractive(Hit hit) const {
    return hit != Hit::None && hit != Hit::Header;
}

void SettingsWindow::Activate(Hit hit) {
    if (hit == Hit::None || IsHitDisabled(hit)) return;
    switch (hit) {
        case Hit::Close: Hide(); break;
        case Hit::Minimize: ShowWindow(hwnd_, SW_MINIMIZE); break;
        case Hit::ChooseVideo: app_->ChooseVideo(); break;
        case Hit::PauseResume: app_->TogglePause(); break;
        case Hit::RestoreDesktop: app_->RestoreDesktop(); break;
        case Hit::BatteryRow: app_->TogglePauseOnBattery(); break;
        case Hit::OccludedRow: app_->TogglePauseWhenOccluded(); break;
        case Hit::AutoStartRow: app_->ToggleAutoStart(); break;
        case Hit::Fps15: app_->SetFpsCap(15); break;
        case Hit::Fps24: app_->SetFpsCap(24); break;
        case Hit::Fps30: app_->SetFpsCap(30); break;
        case Hit::Fps60: app_->SetFpsCap(60); break;
        case Hit::FitCover: app_->SetFitMode(FitMode::Cover); break;
        case Hit::FitContain: app_->SetFitMode(FitMode::Contain); break;
        case Hit::FitCenter: app_->SetFitMode(FitMode::Center); break;
        default: break;
    }
}

void SettingsWindow::Paint() {
    if (!memDc_ || !pixelWidth_ || !pixelHeight_ || !app_) return;
    const EngineStatus& status = app_->Engine()->Status();
    const AppConfig& config = app_->Config();

    Gdiplus::Graphics g(memDc_);
    g.SetPageUnit(Gdiplus::UnitPixel);
    g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
    g.SetInterpolationMode(Gdiplus::InterpolationModeHighQualityBicubic);
    g.SetPixelOffsetMode(Gdiplus::PixelOffsetModeHighQuality);
    g.SetTextRenderingHint(Gdiplus::TextRenderingHintClearTypeGridFit);
    g.ScaleTransform(scale_, scale_);

    // Background with a barely-there cool gradient.
    Gdiplus::LinearGradientBrush bg(Gdiplus::PointF(0, 0), Gdiplus::PointF(0, kWinH), Hex(0xF6F9F7), Hex(0xEEF4F1));
    g.FillRectangle(&bg, 0.0f, 0.0f, kWinW, kWinH);

    // ---------- Header ----------
    DrawLogo(g, 28.0f, 23.0f, 42.0f);
    DrawLabel(g, L"轻幕", 82.0f, 17.0f, 190.0f, 34.0f, 26.0f, Gdiplus::FontStyleBold, Hex(0x102C26));
    DrawLabel(g, L"LiteWall  ·  低功耗动态壁纸", 83.0f, 49.0f, 300.0f, 18.0f, 11.4f, Gdiplus::FontStyleRegular, Hex(0x6A7D76));
    {
        const bool minHot = hot_ == Hit::Minimize || pressed_ == Hit::Minimize;
        const bool closeHot = hot_ == Hit::Close || pressed_ == Hit::Close;
        if (minHot) {
            Gdiplus::SolidBrush hover(Hex(0xE8F0ED));
            FillRoundRect(g, 416.0f, 25.0f, 34.0f, 32.0f, 9.0f, hover);
        }
        if (closeHot) {
            Gdiplus::SolidBrush hover(Hex(0xFAE7E2));
            FillRoundRect(g, 458.0f, 25.0f, 34.0f, 32.0f, 9.0f, hover);
        }
        Gdiplus::Pen minPen(minHot ? Hex(0x173D35) : Hex(0x61766F), 1.6f);
        g.DrawLine(&minPen, 428.0f, 42.0f, 438.0f, 42.0f);
        Gdiplus::Pen closePen(closeHot ? Hex(0xA94335) : Hex(0x61766F), 1.6f);
        g.DrawLine(&closePen, 470.0f, 36.0f, 480.0f, 46.0f);
        g.DrawLine(&closePen, 480.0f, 36.0f, 470.0f, 46.0f);
    }

    // ---------- Hero ----------
    const float heroX = 28.0f, heroY = 88.0f, heroW = 464.0f, heroH = 182.0f;
    Gdiplus::GraphicsPath heroClip;
    AddRoundRect(heroClip, heroX, heroY, heroW, heroH, 20.0f);
    {
        Gdiplus::GraphicsState hs = g.Save();
        g.SetClip(&heroClip, Gdiplus::CombineModeIntersect);
        Gdiplus::LinearGradientBrush heroBg(Gdiplus::PointF(heroX, heroY), Gdiplus::PointF(heroX + heroW, heroY + heroH), Hex(0x0F5C54), Hex(0x082D2A));
        g.FillRectangle(&heroBg, heroX, heroY, heroW, heroH);
        bool drewThumb = false;
        if (thumbnail_ && thumbnail_->GetWidth() > 0 && thumbnail_->GetHeight() > 0) {
            const float srcW = static_cast<float>(thumbnail_->GetWidth());
            const float srcH = static_cast<float>(thumbnail_->GetHeight());
            const float targetAspect = heroW / heroH;
            const float imageAspect = srcW / srcH;
            float cropW = srcW, cropH = srcH, sx = 0, sy = 0;
            if (imageAspect > targetAspect) {
                cropW = srcH * targetAspect;
                sx = (srcW - cropW) * 0.5f;
            } else {
                cropH = srcW / targetAspect;
                sy = (srcH - cropH) * 0.5f;
            }
            Gdiplus::RectF dest(heroX, heroY, heroW, heroH);
            g.DrawImage(thumbnail_, dest, sx, sy, cropW, cropH, Gdiplus::UnitPixel);
            drewThumb = true;
        }
        if (!drewThumb) {
            DrawHeroArt(g, heroX, heroY, heroW, heroH);
        }
        // Soft top shade for the status pill, and stronger bottom shade for title legibility.
        Gdiplus::LinearGradientBrush topShade(Gdiplus::PointF(0, heroY), Gdiplus::PointF(0, heroY + 58.0f), Gdiplus::Color(48, 2, 20, 18), Gdiplus::Color(0, 2, 20, 18));
        g.FillRectangle(&topShade, heroX, heroY, heroW, 58.0f);
        Gdiplus::LinearGradientBrush bottomShade(Gdiplus::PointF(0, heroY + 84.0f), Gdiplus::PointF(0, heroY + heroH), Gdiplus::Color(0, 3, 18, 16), Gdiplus::Color(232, 3, 18, 16));
        g.FillRectangle(&bottomShade, heroX, heroY + 84.0f, heroW, heroH - 84.0f);
        g.Restore(hs);
    }
    StrokeRoundRect(g, heroX, heroY, heroW, heroH, 20.0f, Gdiplus::Color(30, 245, 255, 251), 1.0f);

    // Status pill.
    {
        const std::wstring headline = StatusHeadline(status);
        const float pillFont = 11.6f;
        const float measured = MeasureLabel(g, headline, pillFont);
        const float pillW = std::max(102.0f, measured + 39.0f);
        Gdiplus::SolidBrush pillBg(Gdiplus::Color(162, 4, 25, 22));
        FillRoundRect(g, 44.0f, 102.0f, pillW, 26.0f, 13.0f, pillBg);
        Gdiplus::Color dotColor = Hex(0x7DE3C2);
        if (status.error) dotColor = Hex(0xFF9D8F);
        else if (!status.hasVideo || !status.shouldPlay) dotColor = status.hasVideo ? Hex(0xF8CC87) : Hex(0xC8D9D3);
        Gdiplus::SolidBrush dotBrush(dotColor);
        g.FillEllipse(&dotBrush, 54.0f, 112.0f, 6.0f, 6.0f);
        DrawLabel(g, headline, 66.0f, 102.0f, pillW - 22.0f, 26.0f, pillFont, Gdiplus::FontStyleRegular, Gdiplus::Color(242, 255, 255, 255));
    }

    // Hero bottom text.
    if (!status.hasVideo && status.error) {
        const std::wstring detail = status.errorMessage.empty() ? L"请重新选择视频，或检查系统解码器" : status.errorMessage;
        DrawLabel(g, L"视频没有打开成功", 44.0f, 201.0f, 400.0f, 28.0f, 18.0f, Gdiplus::FontStyleBold, Gdiplus::Color(255, 255, 255, 255));
        DrawLabel(g, detail, 44.0f, 233.0f, 420.0f, 18.0f, 11.4f, Gdiplus::FontStyleRegular, Gdiplus::Color(245, 255, 208, 187), Gdiplus::StringAlignmentNear, true);
    } else if (status.hasVideo || !status.path.empty()) {
        const std::wstring name = status.path.empty() ? FileName(app_->PreviewVideoPath()) : FileName(status.path);
        std::wstring meta;
        if (status.error) {
            meta = status.errorMessage.empty() ? L"请重新选择视频，或检查系统解码器" : status.errorMessage;
        } else if (!status.hasVideo) {
            meta = L"准备打开视频…";
        } else {
            wchar_t buffer[192];
            swprintf_s(buffer, L"%d × %d   ·   %d FPS 上限   ·   静音循环", status.videoWidth, status.videoHeight, config.fpsCap);
            meta = buffer;
        }
        DrawLabel(g, name, 44.0f, 201.0f, 400.0f, 28.0f, 18.0f, Gdiplus::FontStyleBold, Gdiplus::Color(255, 255, 255, 255), Gdiplus::StringAlignmentNear, true);
        DrawLabel(g, meta, 44.0f, 233.0f, 420.0f, 18.0f, 11.4f, Gdiplus::FontStyleRegular,
                  status.error ? Gdiplus::Color(245, 255, 208, 187) : Gdiplus::Color(222, 226, 242, 237), Gdiplus::StringAlignmentNear, true);
    } else {
        DrawLabel(g, L"把喜欢的画面，留在桌面", 44.0f, 199.0f, 380.0f, 30.0f, 19.0f, Gdiplus::FontStyleBold, Gdiplus::Color(255, 250, 250, 245));
        DrawLabel(g, L"选择一段本地视频，循环、静音、低功耗播放", 44.0f, 233.0f, 400.0f, 18.0f, 11.4f, Gdiplus::FontStyleRegular, Gdiplus::Color(220, 220, 239, 233));
    }

    // ---------- Action buttons ----------
    {
        const bool hover = hot_ == Hit::ChooseVideo;
        const bool press = pressed_ == Hit::ChooseVideo;
        Gdiplus::SolidBrush fill(press ? Hex(0x0A5953) : hover ? Hex(0x0C6B63) : Hex(0x0F766E));
        FillRoundRect(g, 28.0f, 282.0f, 212.0f, 46.0f, 13.0f, fill);
        Gdiplus::Pen plusPen(Gdiplus::Color(255, 255, 255, 255), 1.8f);
        plusPen.SetStartCap(Gdiplus::LineCapRound);
        plusPen.SetEndCap(Gdiplus::LineCapRound);
        g.DrawLine(&plusPen, 76.0f, 305.0f, 88.0f, 305.0f);
        g.DrawLine(&plusPen, 82.0f, 299.0f, 82.0f, 311.0f);
        DrawLabel(g, L"选择视频", 98.0f, 282.0f, 116.0f, 46.0f, 14.0f, Gdiplus::FontStyleBold, Gdiplus::Color(255, 255, 255, 255));
    }
    {
        const bool disabled = IsHitDisabled(Hit::PauseResume);
        const bool hover = hot_ == Hit::PauseResume && !disabled;
        const bool press = pressed_ == Hit::PauseResume && !disabled;
        Gdiplus::SolidBrush fill(disabled ? Hex(0xF8FAF9) : press ? Hex(0xE4EFEA) : hover ? Hex(0xF0F6F3) : Gdiplus::Color(255, 255, 255, 255));
        FillRoundRect(g, 248.0f, 282.0f, 116.0f, 46.0f, 13.0f, fill);
        StrokeRoundRect(g, 248.0f, 282.0f, 116.0f, 46.0f, 13.0f, disabled ? Hex(0xE9EFEC) : Hex(0xD8E4DE), 1.0f);
        const Gdiplus::Color textColor = disabled ? Hex(0xADBBB5) : Hex(0x183F37);
        const Gdiplus::Color iconColor = disabled ? Hex(0xBAC7C1) : Hex(0x0F766E);
        Gdiplus::SolidBrush iconBrush(iconColor);
        const bool playingNow = app_->Engine()->Status().shouldPlay;
        if (!playingNow) {
            Gdiplus::GraphicsPath tri;
            tri.AddLine(273.0f, 299.0f, 284.0f, 305.0f);
            tri.AddLine(284.0f, 305.0f, 273.0f, 311.0f);
            tri.CloseFigure();
            g.FillPath(&iconBrush, &tri);
            Gdiplus::Pen tip(iconColor, 2.0f);
            tip.SetLineJoin(Gdiplus::LineJoinRound);
            g.DrawPath(&tip, &tri);
        } else {
            FillRoundRect(g, 274.0f, 299.0f, 3.2f, 12.0f, 1.6f, iconBrush);
            FillRoundRect(g, 281.0f, 299.0f, 3.2f, 12.0f, 1.6f, iconBrush);
        }
        DrawLabel(g, playingNow ? L"暂停播放" : L"继续播放", 291.0f, 282.0f, 66.0f, 46.0f, 13.2f, Gdiplus::FontStyleRegular, textColor);
    }
    {
        const bool disabled = IsHitDisabled(Hit::RestoreDesktop);
        const bool hover = hot_ == Hit::RestoreDesktop && !disabled;
        const bool press = pressed_ == Hit::RestoreDesktop && !disabled;
        Gdiplus::SolidBrush fill(disabled ? Hex(0xF8FAF9) : press ? Hex(0xE4EFEA) : hover ? Hex(0xF0F6F3) : Gdiplus::Color(255, 255, 255, 255));
        FillRoundRect(g, 372.0f, 282.0f, 120.0f, 46.0f, 13.0f, fill);
        StrokeRoundRect(g, 372.0f, 282.0f, 120.0f, 46.0f, 13.0f, disabled ? Hex(0xE9EFEC) : Hex(0xD8E4DE), 1.0f);
        const Gdiplus::Color textColor = disabled ? Hex(0xADBBB5) : Hex(0x3E5951);
        DrawLabel(g, L"恢复桌面", 372.0f, 282.0f, 120.0f, 46.0f, 13.2f, Gdiplus::FontStyleRegular, textColor, Gdiplus::StringAlignmentCenter);
    }

    // ---------- Section title ----------
    DrawLabel(g, L"节能策略", 30.0f, 342.0f, 160.0f, 22.0f, 14.6f, Gdiplus::FontStyleBold, Hex(0x173B33));
    DrawLabel(g, L"实时生效", 390.0f, 345.0f, 102.0f, 18.0f, 10.8f, Gdiplus::FontStyleRegular, Hex(0x83958E), Gdiplus::StringAlignmentFar);

    // ---------- Energy card ----------
    {
        Gdiplus::SolidBrush shadow(Gdiplus::Color(13, 23, 61, 51));
        FillRoundRect(g, 29.0f, 371.0f, 462.0f, 214.0f, 16.0f, shadow);
        Gdiplus::SolidBrush card(Gdiplus::Color(255, 255, 255, 255));
        FillRoundRect(g, 28.0f, 368.0f, 464.0f, 214.0f, 16.0f, card);
        StrokeRoundRect(g, 28.0f, 368.0f, 464.0f, 214.0f, 16.0f, Hex(0xE0EAE5), 1.0f);

        // Hover backgrounds for full-row toggles.
        if (hot_ == Hit::BatteryRow || pressed_ == Hit::BatteryRow) {
            Gdiplus::SolidBrush hover(Hex(0xF2F7F4));
            FillRoundRect(g, 34.0f, 372.0f, 452.0f, 45.0f, 10.0f, hover);
        }
        if (hot_ == Hit::OccludedRow || pressed_ == Hit::OccludedRow) {
            Gdiplus::SolidBrush hover(Hex(0xF2F7F4));
            FillRoundRect(g, 34.0f, 420.0f, 452.0f, 45.0f, 10.0f, hover);
        }
        // Separator lines.
        Gdiplus::Pen sep(Hex(0xEDF2EF), 1.0f);
        g.DrawLine(&sep, 48.0f, 470.0f, 472.0f, 470.0f);
        g.DrawLine(&sep, 48.0f, 522.0f, 472.0f, 522.0f);

        // Rows 1-2: toggles.
        DrawLabel(g, L"使用电池时自动暂停", 48.0f, 381.0f, 350.0f, 19.0f, 13.8f, Gdiplus::FontStyleRegular, Hex(0x183B34));
        DrawLabel(g, L"拔掉电源后停止解码，只保留当前画面", 48.0f, 401.0f, 350.0f, 16.0f, 10.9f, Gdiplus::FontStyleRegular, Hex(0x7D9089));
        DrawToggle(g, 432.0f, 384.0f, config.pauseOnBattery, hot_ == Hit::BatteryRow);

        DrawLabel(g, L"桌面被遮挡时自动暂停", 48.0f, 429.0f, 350.0f, 19.0f, 13.8f, Gdiplus::FontStyleRegular, Hex(0x183B34));
        DrawLabel(g, L"全屏应用或最大化窗口盖住桌面时停止渲染", 48.0f, 449.0f, 360.0f, 16.0f, 10.9f, Gdiplus::FontStyleRegular, Hex(0x7D9089));
        DrawToggle(g, 432.0f, 432.0f, config.pauseWhenOccluded, hot_ == Hit::OccludedRow);

        // Row 3: FPS segmented.
        DrawLabel(g, L"帧率上限", 48.0f, 479.0f, 180.0f, 20.0f, 13.8f, Gdiplus::FontStyleRegular, Hex(0x183B34));
        DrawLabel(g, L"推荐 24 FPS，流畅与省电的平衡", 48.0f, 500.0f, 280.0f, 16.0f, 10.9f, Gdiplus::FontStyleRegular, Hex(0x7D9089));
        {
            Gdiplus::SolidBrush track(Hex(0xF0F5F2));
            FillRoundRect(g, 328.0f, 479.0f, 144.0f, 30.0f, 9.0f, track);
            const int fpsValues[4] = {15, 24, 30, 60};
            const wchar_t* labels[4] = {L"15", L"24", L"30", L"60"};
            for (int i = 0; i < 4; ++i) {
                const float cx = 331.0f + i * 35.0f;
                const bool selected = config.fpsCap == fpsValues[i];
                const bool hovered = hot_ == static_cast<Hit>(static_cast<int>(Hit::Fps15) + i);
                if (selected) {
                    Gdiplus::SolidBrush active(Gdiplus::Color(255, 255, 255, 255));
                    FillRoundRect(g, cx, 482.0f, 33.0f, 24.0f, 7.0f, active);
                    StrokeRoundRect(g, cx, 482.0f, 33.0f, 24.0f, 7.0f, Hex(0xD7E3DD), 0.8f);
                } else if (hovered) {
                    Gdiplus::SolidBrush hover(Hex(0xE5EEEA));
                    FillRoundRect(g, cx, 482.0f, 33.0f, 24.0f, 7.0f, hover);
                }
                DrawLabel(g, labels[i], cx, 482.0f, 33.0f, 24.0f, 11.4f, selected ? Gdiplus::FontStyleBold : Gdiplus::FontStyleRegular,
                          selected ? Hex(0x0E665D) : Hex(0x667B73), Gdiplus::StringAlignmentCenter);
            }
        }

        // Row 4: Fit segmented.
        DrawLabel(g, L"画面适配", 48.0f, 529.0f, 180.0f, 20.0f, 13.8f, Gdiplus::FontStyleRegular, Hex(0x183B34));
        DrawLabel(g, L"铺满裁切、完整显示，或按原始尺寸居中", 48.0f, 550.0f, 246.0f, 16.0f, 10.9f, Gdiplus::FontStyleRegular, Hex(0x7D9089));
        {
            Gdiplus::SolidBrush track(Hex(0xF0F5F2));
            FillRoundRect(g, 300.0f, 529.0f, 172.0f, 30.0f, 9.0f, track);
            const wchar_t* labels[3] = {L"铺满裁切", L"完整显示", L"居中"};
            const float cellX[3] = {303.0f, 367.0f, 431.0f};
            const float cellW[3] = {62.0f, 62.0f, 38.0f};
            const FitMode modes[3] = {FitMode::Cover, FitMode::Contain, FitMode::Center};
            const Hit hits[3] = {Hit::FitCover, Hit::FitContain, Hit::FitCenter};
            for (int i = 0; i < 3; ++i) {
                const float cx = cellX[i];
                const float cw = cellW[i];
                const bool selected = config.fitMode == modes[i];
                const bool hovered = hot_ == hits[i];
                if (selected) {
                    Gdiplus::SolidBrush active(Gdiplus::Color(255, 255, 255, 255));
                    FillRoundRect(g, cx, 532.0f, cw, 24.0f, 7.0f, active);
                    StrokeRoundRect(g, cx, 532.0f, cw, 24.0f, 7.0f, Hex(0xD7E3DD), 0.8f);
                } else if (hovered) {
                    Gdiplus::SolidBrush hover(Hex(0xE5EEEA));
                    FillRoundRect(g, cx, 532.0f, cw, 24.0f, 7.0f, hover);
                }
                DrawLabel(g, labels[i], cx, 532.0f, cw, 24.0f, 11.2f, selected ? Gdiplus::FontStyleBold : Gdiplus::FontStyleRegular,
                          selected ? Hex(0x0E665D) : Hex(0x667B73), Gdiplus::StringAlignmentCenter);
            }
        }
    }

    // ---------- Startup card ----------
    {
        Gdiplus::SolidBrush shadow(Gdiplus::Color(12, 23, 61, 51));
        FillRoundRect(g, 29.0f, 595.0f, 462.0f, 58.0f, 16.0f, shadow);
        Gdiplus::SolidBrush card(Gdiplus::Color(255, 255, 255, 255));
        FillRoundRect(g, 28.0f, 592.0f, 464.0f, 58.0f, 16.0f, card);
        StrokeRoundRect(g, 28.0f, 592.0f, 464.0f, 58.0f, 16.0f, Hex(0xE0EAE5), 1.0f);
        if (hot_ == Hit::AutoStartRow || pressed_ == Hit::AutoStartRow) {
            Gdiplus::SolidBrush hover(Hex(0xF2F7F4));
            FillRoundRect(g, 34.0f, 596.0f, 452.0f, 50.0f, 11.0f, hover);
        }
        DrawLabel(g, L"开机自动启动", 48.0f, 601.0f, 350.0f, 20.0f, 13.8f, Gdiplus::FontStyleRegular, Hex(0x183B34));
        DrawLabel(g, L"静默进入托盘，不弹出设置窗口", 48.0f, 622.0f, 350.0f, 16.0f, 10.9f, Gdiplus::FontStyleRegular, Hex(0x7D9089));
        DrawToggle(g, 432.0f, 609.0f, config.autoStart, hot_ == Hit::AutoStartRow);
    }

    // ---------- Footer ----------
    Gdiplus::SolidBrush footDot(Hex(0x70B9A8));
    g.FillEllipse(&footDot, 31.0f, 669.0f, 5.0f, 5.0f);
    DrawLabel(g, L"关闭窗口后仍在托盘运行", 43.0f, 661.0f, 300.0f, 20.0f, 10.9f, Gdiplus::FontStyleRegular, Hex(0x72867F));
    DrawLabel(g, L"v1.0  ·  原生单文件", 342.0f, 661.0f, 150.0f, 20.0f, 10.9f, Gdiplus::FontStyleRegular, Hex(0x81948D), Gdiplus::StringAlignmentFar);
}

LRESULT CALLBACK SettingsWindow::WindowProc(HWND hwnd, UINT message, WPARAM wParam, LPARAM lParam) {
    SettingsWindow* self = reinterpret_cast<SettingsWindow*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    if (message == WM_NCCREATE) {
        auto* cs = reinterpret_cast<CREATESTRUCTW*>(lParam);
        self = static_cast<SettingsWindow*>(cs->lpCreateParams);
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
        if (self) self->hwnd_ = hwnd;
    }
    if (!self) return DefWindowProcW(hwnd, message, wParam, lParam);
    return self->HandleMessage(message, wParam, lParam);
}

LRESULT SettingsWindow::HandleMessage(UINT message, WPARAM wParam, LPARAM lParam) {
    if (message == kMsgThumbReady) {
        OnThumbnailReady(static_cast<uint64_t>(wParam), reinterpret_cast<HBITMAP>(lParam));
        return 0;
    }
    switch (message) {
        case WM_ERASEBKGND:
            return 1;
        case WM_SIZE: {
            if (wParam == SIZE_MINIMIZED) return 0;
            const int w = LOWORD(lParam);
            const int h = HIWORD(lParam);
            if (w > 0 && h > 0) {
                EnsureBackbuffer(w, h);
                InvalidateRect(hwnd_, nullptr, FALSE);
            }
            return 0;
        }
        case WM_DPICHANGED: {
            RecomputeMetrics(false);
            const int w = static_cast<int>(std::lround(kWinW * scale_));
            const int h = static_cast<int>(std::lround(kWinH * scale_));
            int x = 0;
            int y = 0;
            if (const RECT* suggested = reinterpret_cast<const RECT*>(lParam)) {
                x = suggested->left;
                y = suggested->top;
            }
            HMONITOR monitor = MonitorFromWindow(hwnd_, MONITOR_DEFAULTTONEAREST);
            MONITORINFO info{sizeof(info)};
            if (monitor && GetMonitorInfoW(monitor, &info)) {
                const int workW = info.rcWork.right - info.rcWork.left;
                const int workH = info.rcWork.bottom - info.rcWork.top;
                x = info.rcWork.left + (workW - w) / 2;
                y = info.rcWork.top + (workH - h) / 2;
            }
            SetWindowPos(hwnd_, nullptr, x, y, w, h, SWP_NOZORDER | SWP_NOACTIVATE);
            LoadThumbnail();
            InvalidateRect(hwnd_, nullptr, FALSE);
            return 0;
        }
        case WM_GETMINMAXINFO: {
            auto* info = reinterpret_cast<MINMAXINFO*>(lParam);
            if (pixelWidth_ > 0 && pixelHeight_ > 0) {
                info->ptMaxTrackSize.x = pixelWidth_;
                info->ptMaxTrackSize.y = pixelHeight_;
                info->ptMinTrackSize.x = pixelWidth_;
                info->ptMinTrackSize.y = pixelHeight_;
            }
            return 0;
        }
        case WM_PAINT: {
            PAINTSTRUCT ps{};
            HDC dc = BeginPaint(hwnd_, &ps);
            RECT rc{};
            GetClientRect(hwnd_, &rc);
            const int w = rc.right - rc.left;
            const int h = rc.bottom - rc.top;
            if (w > 0 && h > 0) {
                EnsureBackbuffer(w, h);
                Paint();
                if (memDc_) BitBlt(dc, 0, 0, w, h, memDc_, 0, 0, SRCCOPY);
            }
            EndPaint(hwnd_, &ps);
            return 0;
        }
        case WM_SETCURSOR: {
            if (LOWORD(lParam) == HTCLIENT) {
                POINT pt{};
                GetCursorPos(&pt);
                ScreenToClient(hwnd_, &pt);
                const Hit hit = HitTest(static_cast<float>(pt.x) / scale_, static_cast<float>(pt.y) / scale_);
                const bool hand = IsInteractive(hit) && !IsHitDisabled(hit);
                SetCursor(LoadCursorW(nullptr, hand ? IDC_HAND : IDC_ARROW));
                return TRUE;
            }
            break;
        }
        case WM_MOUSEMOVE: {
            const float x = static_cast<float>(GET_X_LPARAM(lParam)) / scale_;
            const float y = static_cast<float>(GET_Y_LPARAM(lParam)) / scale_;
            const Hit hit = HitTest(x, y);
            if (hit != hot_) {
                hot_ = hit;
                InvalidateRect(hwnd_, nullptr, FALSE);
            }
            if (!trackingMouse_) {
                TRACKMOUSEEVENT tme{sizeof(tme), TME_LEAVE, hwnd_, 0};
                TrackMouseEvent(&tme);
                trackingMouse_ = true;
            }
            return 0;
        }
        case WM_MOUSELEAVE: {
            trackingMouse_ = false;
            if (hot_ != Hit::None) {
                hot_ = Hit::None;
                InvalidateRect(hwnd_, nullptr, FALSE);
            }
            return 0;
        }
        case WM_LBUTTONDOWN: {
            const float x = static_cast<float>(GET_X_LPARAM(lParam)) / scale_;
            const float y = static_cast<float>(GET_Y_LPARAM(lParam)) / scale_;
            const Hit hit = HitTest(x, y);
            if (hit == Hit::Header) {
                ReleaseCapture();
                SendMessageW(hwnd_, WM_NCLBUTTONDOWN, HTCAPTION, 0);
                return 0;
            }
            if (IsInteractive(hit) && !IsHitDisabled(hit)) {
                pressed_ = hit;
                SetCapture(hwnd_);
                InvalidateRect(hwnd_, nullptr, FALSE);
            }
            return 0;
        }
        case WM_LBUTTONUP: {
            if (pressed_ != Hit::None) {
                const Hit wasPressed = pressed_;
                pressed_ = Hit::None;
                if (GetCapture() == hwnd_) ReleaseCapture();
                const float x = static_cast<float>(GET_X_LPARAM(lParam)) / scale_;
                const float y = static_cast<float>(GET_Y_LPARAM(lParam)) / scale_;
                const Hit hit = HitTest(x, y);
                InvalidateRect(hwnd_, nullptr, FALSE);
                if (hit == wasPressed && !IsHitDisabled(hit)) {
                    Activate(hit);
                }
            }
            return 0;
        }
        case WM_CAPTURECHANGED:
            if (pressed_ != Hit::None) {
                pressed_ = Hit::None;
                InvalidateRect(hwnd_, nullptr, FALSE);
            }
            return 0;
        case WM_DROPFILES: {
            HDROP drop = reinterpret_cast<HDROP>(wParam);
            const UINT count = DragQueryFileW(drop, 0xFFFFFFFF, nullptr, 0);
            if (count > 0) {
                const UINT length = DragQueryFileW(drop, 0, nullptr, 0);
                std::wstring path(length + 1, L'\0');
                DragQueryFileW(drop, 0, path.data(), length + 1);
                path.resize(wcslen(path.c_str()));
                DragFinish(drop);
                if (!path.empty() && FileExists(path)) {
                    app_->SetVideoFile(path, false, true);
                }
                return 0;
            }
            DragFinish(drop);
            return 0;
        }
        case WM_KEYDOWN: {
            if (wParam == VK_ESCAPE) {
                Hide();
                return 0;
            }
            if ((GetKeyState(VK_CONTROL) & 0x8000) != 0) {
                if (wParam == 'O') { app_->ChooseVideo(); return 0; }
                if (wParam == 'P' && app_->Engine()->Status().hasVideo) { app_->TogglePause(); return 0; }
            }
            return 0;
        }
        case WM_SYSCOMMAND:
            if ((wParam & 0xFFF0) == SC_CLOSE) {
                Hide();
                return 0;
            }
            break;
        case WM_CLOSE:
            Hide();
            return 0;
        case WM_DESTROY:
            ReleaseThumbnail();
            ReleaseBackbuffer();
            hwnd_ = nullptr;
            return 0;
        default:
            break;
    }
    return DefWindowProcW(hwnd_, message, wParam, lParam);
}

}  // namespace lw
