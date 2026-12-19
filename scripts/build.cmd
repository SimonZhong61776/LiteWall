@echo off
setlocal EnableExtensions

for %%I in ("%~dp0..") do set "ROOT=%%~fI"
set "BUILD=%ROOT%\build"
if not exist "%BUILD%" mkdir "%BUILD%"

set "VSWHERE=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
if not exist "%VSWHERE%" (
  echo [build] vswhere.exe not found at "%VSWHERE%"
  exit /b 1
)
set "VSINSTALL="
for /f "usebackq delims=" %%I in (`"%VSWHERE%" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do set "VSINSTALL=%%I"
if not defined VSINSTALL (
  echo [build] Visual Studio C++ Build Tools not found
  exit /b 1
)
call "%VSINSTALL%\Common7\Tools\VsDevCmd.bat" -arch=x64 -host_arch=x64 >nul
if errorlevel 1 exit /b 1

pushd "%ROOT%\src"
rc /nologo /fo "%BUILD%\app.res" app.rc
if errorlevel 1 (
  popd
  exit /b 1
)
popd

pushd "%BUILD%"
cl /nologo /utf-8 /std:c++20 /EHsc /O2 /Ot /Oi /MT /GL /W4 /MP /DUNICODE /D_UNICODE ^
  /I"%ROOT%\src" /Fe:"LiteWall.exe" ^
  "%ROOT%\src\main.cpp" "%ROOT%\src\app.cpp" "%ROOT%\src\settings_window.cpp" ^
  "%ROOT%\src\wallpaper_engine.cpp" "%ROOT%\src\video_player.cpp" "%ROOT%\src\frame_timer.cpp" ^
  "%ROOT%\src\gfx.cpp" "%ROOT%\src\desktop_host.cpp" "%ROOT%\src\util.cpp" ^
  "%ROOT%\src\core\geometry.cpp" "%ROOT%\src\core\pacing.cpp" "%ROOT%\src\core\scheduler.cpp" "%ROOT%\src\core\config.cpp" ^
  /link /LTCG /OPT:REF /OPT:ICF /INCREMENTAL:NO /SUBSYSTEM:WINDOWS /MANIFEST:NO ^
  app.res user32.lib gdi32.lib gdiplus.lib shell32.lib shlwapi.lib ole32.lib oleaut32.lib uuid.lib ^
  dwmapi.lib dcomp.lib d3d11.lib dxgi.lib mfplat.lib mfreadwrite.lib mfuuid.lib mf.lib ^
  propsys.lib version.lib advapi32.lib wtsapi32.lib comdlg32.lib
if errorlevel 1 (
  popd
  exit /b 1
)
popd

for %%F in ("%BUILD%\LiteWall.exe") do echo [build] %%~nxF  %%~zF bytes
icacls "%BUILD%\LiteWall.exe" /setintegritylevel Medium >nul 2>nul
exit /b 0
