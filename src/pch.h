#pragma once

#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif

#include <windows.h>
#include <windowsx.h>
#include <commdlg.h>
#include <shellapi.h>
#include <shlobj.h>
#include <shobjidl.h>
#include <shlwapi.h>
#include <shlguid.h>
#include <dwmapi.h>
#include <d2d1.h>
#include <dcomp.h>
#include <d3d10.h>
#include <d3d11.h>
#include <d3d11_1.h>
#include <dxgi1_3.h>
#include <mfapi.h>
#include <mfidl.h>
#include <mfobjects.h>
#include <mfreadwrite.h>
#include <mferror.h>
#include <mftransform.h>
#include <propvarutil.h>
#include <wrl/client.h>

#include <algorithm>
#include <deque>
#include <memory>
#include <thread>
#include <string>
#include <vector>

using std::max;
using std::min;

#include <gdiplus.h>
#include <wtsapi32.h>
