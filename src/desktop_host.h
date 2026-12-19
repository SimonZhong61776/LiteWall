#pragma once

#include "pch.h"

namespace lw {

constexpr wchar_t kWallpaperWindowClass[] = L"LiteWall.Surface";

struct DesktopPlacement {
    HWND parent = nullptr;
    HWND defView = nullptr;
    bool belowDefView = false;
    int x = 0;
    int y = 0;
    int width = 0;
    int height = 0;
    std::wstring topology;

    bool SameTarget(const DesktopPlacement& other) const {
        return parent == other.parent && defView == other.defView && belowDefView == other.belowDefView;
    }
};

void RegisterWallpaperWindowClass(HINSTANCE instance);
bool ProbeDesktop(DesktopPlacement* placement, std::wstring* error);
HWND CreateWallpaperWindow(HINSTANCE instance, const DesktopPlacement& placement, std::wstring* error);
bool PlaceWallpaperWindow(HWND hwnd, const DesktopPlacement& placement, std::wstring* error);

}  // namespace lw
