#include "pch.h"
#include "desktop_host.h"
#include "util.h"

#ifndef WS_EX_NOREDIRECTIONBITMAP
#define WS_EX_NOREDIRECTIONBITMAP 0x00200000L
#endif

namespace lw {
namespace {

LRESULT CALLBACK WallpaperWindowProc(HWND hwnd, UINT message, WPARAM wParam, LPARAM lParam) {
    switch (message) {
        case WM_ERASEBKGND:
            return 1;
        case WM_PAINT: {
            PAINTSTRUCT ps;
            BeginPaint(hwnd, &ps);
            EndPaint(hwnd, &ps);
            return 0;
        }
        case WM_NCHITTEST:
            return HTTRANSPARENT;
        case WM_MOUSEACTIVATE:
            return MA_NOACTIVATE;
        default:
            return DefWindowProcW(hwnd, message, wParam, lParam);
    }
}

struct EnumDesktopContext {
    HWND progman = nullptr;
    HWND defViewOwner = nullptr;
    HWND defView = nullptr;
};

BOOL CALLBACK EnumDesktopProc(HWND hwnd, LPARAM lParam) {
    auto* context = reinterpret_cast<EnumDesktopContext*>(lParam);
    HWND defView = FindWindowExW(hwnd, nullptr, L"SHELLDLL_DefView", nullptr);
    if (defView) {
        context->defViewOwner = hwnd;
        context->defView = defView;
        return FALSE;
    }
    return TRUE;
}

HWND FindRaisedWallpaperWorker(HWND progman) {
    if (!progman) return nullptr;
    const int virtualWidth = GetSystemMetrics(SM_CXVIRTUALSCREEN);
    const int virtualHeight = GetSystemMetrics(SM_CYVIRTUALSCREEN);
    HWND child = nullptr;
    while ((child = FindWindowExW(progman, child, L"WorkerW", nullptr)) != nullptr) {
        if (!IsWindowVisible(child)) continue;
        RECT rect{};
        if (!GetWindowRect(child, &rect)) continue;
        const int width = rect.right - rect.left;
        const int height = rect.bottom - rect.top;
        if (width >= virtualWidth * 9 / 10 && height >= virtualHeight * 9 / 10) return child;
    }
    return nullptr;
}

std::wstring LastErrorText(const wchar_t* prefix, DWORD code = GetLastError()) {
    wchar_t buffer[64];
    swprintf_s(buffer, L"0x%08lX", code);
    return std::wstring(prefix) + L"（" + buffer + L"）";
}

}  // namespace

void RegisterWallpaperWindowClass(HINSTANCE instance) {
    static bool registered = false;
    if (registered) return;
    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.style = CS_HREDRAW | CS_VREDRAW;
    wc.lpfnWndProc = WallpaperWindowProc;
    wc.hInstance = instance;
    wc.hCursor = nullptr;
    wc.hbrBackground = nullptr;
    wc.lpszClassName = kWallpaperWindowClass;
    if (RegisterClassExW(&wc) || GetLastError() == ERROR_CLASS_ALREADY_EXISTS) registered = true;
}

bool ProbeDesktop(DesktopPlacement* placement, std::wstring* error) {
    if (!placement) return false;
    *placement = {};
    HWND progman = FindWindowW(L"Progman", nullptr);
    if (!progman) {
        if (error) *error = L"未找到 Windows 桌面宿主（Progman）";
        return false;
    }

    const LONG_PTR exStyle = GetWindowLongPtrW(progman, GWL_EXSTYLE);
    HWND defViewInProgman = FindWindowExW(progman, nullptr, L"SHELLDLL_DefView", nullptr);
    const bool raised = (exStyle & WS_EX_NOREDIRECTIONBITMAP) != 0;

    HWND parent = nullptr;
    HWND defView = nullptr;
    bool belowDefView = false;
    std::wstring topology;

    if (raised && defViewInProgman) {
        // Windows 11 24H2+ / 25H2: Progman is a no-redirection window and owns the
        // layered icon view directly. A composition surface must sit as its child
        // right below SHELLDLL_DefView, above the shell's own wallpaper WorkerW.
        // Windows 11 24H2+: ask the shell to create its child WorkerW wallpaper host.
        // This build responds to (wParam=0, lParam=1); the old (0xD, 1) request is ignored.
        // Parenting into this visible WorkerW keeps the DComp surface above the DWM wallpaper
        // and below the icons after a reboot as well. Fall back to Progman only if the shell
        // did not create the host.
        DWORD_PTR result = 0;
        SendMessageTimeoutW(progman, 0x052C, 0, 1, SMTO_NORMAL, 1200, &result);
        HWND raisedWorker = FindRaisedWallpaperWorker(progman);
        for (int attempt = 0; !raisedWorker && attempt < 6; ++attempt) {
            Sleep(40);
            raisedWorker = FindRaisedWallpaperWorker(progman);
        }
        defView = defViewInProgman;
        if (raisedWorker) {
            parent = raisedWorker;
            belowDefView = false;
            topology = L"raised-workerw";
        } else {
            parent = progman;
            belowDefView = true;
            topology = L"raised";
        }
    } else {
        // Classic topology: ask Progman to spawn the wallpaper WorkerW on demand.
        DWORD_PTR result = 0;
        SendMessageTimeoutW(progman, 0x052C, 0xD, 0x1, SMTO_NORMAL, 1200, &result);
        EnumDesktopContext context;
        context.progman = progman;
        EnumWindows(EnumDesktopProc, reinterpret_cast<LPARAM>(&context));
        if (!context.defViewOwner || !context.defView) {
            if (error) *error = L"未找到桌面图标层（SHELLDLL_DefView）";
            return false;
        }
        defView = context.defView;
        // Standard classic layout: SHELLDLL_DefView lives in Progman, and a top-level
        // WorkerW sibling appears after Progman. Some builds move DefView into WorkerW.
        HWND workerAfter = nullptr;
        HWND candidate = context.defViewOwner;
        const int virtualWidth = GetSystemMetrics(SM_CXVIRTUALSCREEN);
        const int virtualHeight = GetSystemMetrics(SM_CYVIRTUALSCREEN);
        while ((candidate = FindWindowExW(nullptr, candidate, L"WorkerW", nullptr)) != nullptr) {
            RECT workerRect{};
            if (IsWindowVisible(candidate) && GetWindowRect(candidate, &workerRect)) {
                const int workerWidth = workerRect.right - workerRect.left;
                const int workerHeight = workerRect.bottom - workerRect.top;
                if (workerWidth >= virtualWidth * 9 / 10 && workerHeight >= virtualHeight * 9 / 10) {
                    workerAfter = candidate;
                    break;
                }
            }
        }
        if (workerAfter && workerAfter != progman) {
            parent = workerAfter;
            belowDefView = false;
            topology = L"classic-workerw";
        } else if (context.defViewOwner == progman) {
            parent = progman;
            belowDefView = true;
            topology = L"classic-progman";
        } else {
            // Desktop view already hosted inside a WorkerW: place behind its DefView.
            parent = context.defViewOwner;
            belowDefView = true;
            topology = L"classic-host";
        }
    }

    if (!parent || !IsWindow(parent)) {
        if (error) *error = L"未找到可用的桌面壁纸层";
        return false;
    }

    RECT client{};
    GetClientRect(parent, &client);
    int width = client.right - client.left;
    int height = client.bottom - client.top;
    if (width <= 0 || height <= 0) {
        width = GetSystemMetrics(SM_CXVIRTUALSCREEN);
        height = GetSystemMetrics(SM_CYVIRTUALSCREEN);
    }
    POINT origin{GetSystemMetrics(SM_XVIRTUALSCREEN), GetSystemMetrics(SM_YVIRTUALSCREEN)};
    MapWindowPoints(HWND_DESKTOP, parent, &origin, 1);

    placement->parent = parent;
    placement->defView = defView;
    placement->belowDefView = belowDefView;
    placement->x = origin.x;
    placement->y = origin.y;
    placement->width = max(1, width);
    placement->height = max(1, height);
    placement->topology = topology;
    return true;
}

HWND CreateWallpaperWindow(HINSTANCE instance, const DesktopPlacement& placement, std::wstring* error) {
    if (!placement.parent || !IsWindow(placement.parent)) {
        if (error) *error = L"桌面壁纸层当前不可用";
        return nullptr;
    }
    // Raised desktop (Windows 11 24H2+): Progman is WS_EX_NOREDIRECTIONBITMAP, so an ordinary
    // redirected child is never composed. The shell requires a layered child (alpha 255) slotted
    // below SHELLDLL_DefView before a DirectComposition swapchain can become visible.
    const bool raised = placement.topology == L"raised" || placement.topology == L"raised-workerw";
    HWND hwnd = CreateWindowExW(
        raised ? WS_EX_LAYERED : 0, kWallpaperWindowClass, L"", WS_CHILD | WS_VISIBLE | WS_CLIPSIBLINGS,
        placement.x, placement.y, placement.width, placement.height,
        placement.parent, nullptr, instance, nullptr);
    if (!hwnd) {
        if (error) *error = LastErrorText(L"创建桌面壁纸窗口失败");
        return nullptr;
    }
    if (raised && !SetLayeredWindowAttributes(hwnd, 0, 255, LWA_ALPHA)) {
        if (error) *error = LastErrorText(L"SetLayeredWindowAttributes");
        DestroyWindow(hwnd);
        return nullptr;
    }
    if (!PlaceWallpaperWindow(hwnd, placement, error)) {
        DestroyWindow(hwnd);
        return nullptr;
    }
    return hwnd;
}

bool PlaceWallpaperWindow(HWND hwnd, const DesktopPlacement& placement, std::wstring* error) {
    if (!hwnd || !IsWindow(hwnd) || !placement.parent || !IsWindow(placement.parent)) {
        if (error) *error = L"桌面壁纸窗口已失效";
        return false;
    }
    // Never carry WS_POPUP together with WS_CHILD: the raised shell ignores that mix.
    const LONG_PTR style = GetWindowLongPtrW(hwnd, GWL_STYLE);
    SetWindowLongPtrW(hwnd, GWL_STYLE, (style & ~static_cast<LONG_PTR>(WS_POPUP)) | WS_CHILD | WS_CLIPSIBLINGS);

    HWND insertAfter = HWND_TOP;
    UINT flags = SWP_NOACTIVATE | SWP_SHOWWINDOW;
    if (placement.belowDefView) {
        if (!placement.defView || !IsWindow(placement.defView)) {
            if (error) *error = L"桌面图标层已失效";
            return false;
        }
        insertAfter = placement.defView;
    }
    if (!SetWindowPos(hwnd, insertAfter, placement.x, placement.y, placement.width, placement.height, flags)) {
        if (error) *error = LastErrorText(L"放置桌面壁纸窗口失败");
        return false;
    }
    if (placement.belowDefView && placement.parent) {
        // Keep the shell's own wallpaper WorkerW at the bottom of the sibling order.
        HWND shellWorker = nullptr;
        while ((shellWorker = FindWindowExW(placement.parent, shellWorker, L"WorkerW", nullptr)) != nullptr) {
            if (shellWorker == hwnd) continue;
            SetWindowPos(shellWorker, HWND_BOTTOM, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
        }
    }
    return true;
}

}  // namespace lw
