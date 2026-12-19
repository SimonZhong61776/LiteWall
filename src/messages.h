#pragma once

#include <windows.h>

namespace lw {

constexpr UINT WM_APP_PLAYER_EVENT = WM_APP + 10;
constexpr UINT WM_APP_FRAME_DUE = WM_APP + 11;
constexpr UINT WM_APP_SHOW_SETTINGS = WM_APP + 12;
constexpr UINT WM_APP_TRAY = WM_APP + 13;
constexpr UINT WM_APP_ENGINE_CHANGED = WM_APP + 14;

constexpr UINT_PTR TIMER_MONITOR = 1;
constexpr UINT_PTR TIMER_SHELL_CHECK = 2;

constexpr ULONG_PTR COPYDATA_SET_VIDEO = 1;

}  // namespace lw
