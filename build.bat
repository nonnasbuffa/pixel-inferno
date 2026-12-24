@echo off
setlocal
cd /d "%~dp0"

REM way 1: mingw-w64 g++ on PATH (e.g. w64devkit: https://github.com/skeeto/w64devkit). makes one single exe
where g++ >nul 2>nul
if errorlevel 1 goto visualstudio
g++ -O2 -std=c++17 -w src\main.cpp src\net.cpp -Iraylib\include -Lraylib\lib -lraylib -lopengl32 -lgdi32 -lwinmm -lwinhttp -lcrypt32 -static -mwindows -o "pixel inferno.exe"
if errorlevel 1 goto failed
g++ -O2 -std=c++17 -w launcher\launcher.cpp launcher\get.cpp src\net.cpp -Iraylib\include -Lraylib\lib -lraylib -lopengl32 -lgdi32 -lwinmm -lwinhttp -lcrypt32 -ladvapi32 -lshell32 -static -mwindows -o "pixel inferno launcher.exe"
goto done

REM way 2: visual studio with the c++ tools. here the exe needs raylib.dll next to it
:visualstudio
if not defined VSCMD_VER call :findvs
where cl >nul 2>nul
if errorlevel 1 (
    echo no c++ compiler found. install visual studio with "desktop development with c++", or w64devkit
    goto failed
)
if not exist build mkdir build
if not exist build\raylib.lib lib /nologo /def:raylib\lib\raylib.def /machine:x64 /out:build\raylib.lib >nul
cl /nologo /O2 /MT /std:c++17 /EHsc /utf-8 /w /Iraylib\include src\main.cpp src\net.cpp /Fobuild\ /Fe"pixel inferno.exe" /link build\raylib.lib /SUBSYSTEM:WINDOWS /ENTRY:mainCRTStartup
if errorlevel 1 goto failed
if not exist build\launcher mkdir build\launcher
cl /nologo /O2 /MT /std:c++17 /EHsc /utf-8 /w /Iraylib\include launcher\launcher.cpp launcher\get.cpp src\net.cpp /Fobuild\launcher\ /Fe"pixel inferno launcher.exe" /link build\raylib.lib /SUBSYSTEM:WINDOWS /ENTRY:mainCRTStartup
if not errorlevel 1 copy /y raylib\lib\raylib.dll . >nul

:done
if errorlevel 1 goto failed
echo built: pixel inferno.exe and pixel inferno launcher.exe
exit /b 0

:failed
echo build failed
exit /b 1

:findvs
set "VSDIR="
set "VSW=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
if exist "%VSW%" for /f "usebackq delims=" %%i in (`"%VSW%" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do set "VSDIR=%%i"
if not defined VSDIR for %%v in (18 2022 2019) do for %%e in (Community Professional Enterprise BuildTools) do if exist "%ProgramFiles%\Microsoft Visual Studio\%%v\%%e\VC\Auxiliary\Build\vcvars64.bat" set "VSDIR=%ProgramFiles%\Microsoft Visual Studio\%%v\%%e"
if defined VSDIR call "%VSDIR%\VC\Auxiliary\Build\vcvars64.bat" >nul 2>nul
exit /b 0
