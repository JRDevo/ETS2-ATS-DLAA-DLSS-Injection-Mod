@echo off
setlocal
rem Phase 125 unit test of src\dlss_exposure.h + its HLSL on WARP (no GPU needed): mid grey, the issue #42 night scene, all black
rem (no Inf), NaN / Inf pixels, clamp, log-space smoothing + snap, the sampled sub-rect, RGBA16F input, CPU reference match.
rem Output: build\tests\dlss_exposure_test.exe   Run: build\tests\dlss_exposure_test.exe   (exit code 0 = all checks passed)
rem vswhere finds any Visual Studio edition (Community here, Enterprise on the GitHub runner)
set "VSWHERE=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
for /f "usebackq delims=" %%i in (`call "%VSWHERE%" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do set "VSDIR=%%i"
call "%VSDIR%\VC\Auxiliary\Build\vcvars64.bat" >nul
cd /d "%~dp0.."
if not exist build\tests\obj_dlssexposure mkdir build\tests\obj_dlssexposure
cl /nologo /std:c++17 /EHsc /O2 /W4 /DNOMINMAX /I src tests\dlss_exposure_test.cpp /Fe:build\tests\dlss_exposure_test.exe /Fo:build\tests\obj_dlssexposure\ /link d3d11.lib d3dcompiler.lib > build\tests\build_dlss_exposure_test.txt 2>&1
echo exit %ERRORLEVEL% >> build\tests\build_dlss_exposure_test.txt
type build\tests\build_dlss_exposure_test.txt
