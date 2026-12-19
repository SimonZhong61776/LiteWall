@echo off
setlocal EnableExtensions
for %%I in ("%~dp0..") do set "ROOT=%%~fI"
set "BUILD=%ROOT%\build_test"
if not exist "%BUILD%" mkdir "%BUILD%"
set "VSWHERE=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
for /f "usebackq delims=" %%I in (`"%VSWHERE%" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do set "VSINSTALL=%%I"
call "%VSINSTALL%\Common7\Tools\VsDevCmd.bat" -arch=x64 -host_arch=x64 >nul
if errorlevel 1 exit /b 1
pushd "%ROOT%"
cl /nologo /utf-8 /std:c++20 /EHsc /O2 /W4 /I src /Fe:"build_test\TestCore.exe" /Fo:"build_test\\" ^
  tests\test_core.cpp src\core\geometry.cpp src\core\pacing.cpp src\core\scheduler.cpp src\core\config.cpp
if errorlevel 1 (
  popd
  exit /b 1
)
"build_test\TestCore.exe"
set "TEST_EXIT=%ERRORLEVEL%"
popd
exit /b %TEST_EXIT%
