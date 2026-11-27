@echo off
REM SPDX-License-Identifier: GPL-3.0-only
REM NoAdIME one-shot build script (see ARCHITECTURE 11.3 / decision A4)
REM
REM NOTE: this file is intentionally pure ASCII. cmd.exe decodes batch files with
REM the OEM code page; a non-ASCII byte can be mis-decoded into a command
REM separator and silently break parsing ("xxx is not recognized as an internal
REM or external command"). Chinese documentation lives in README.md / BUILD-NOTES.md.
REM
REM Usage:
REM   build.cmd [x64|x86] [release|debug] [nopackage]
REM
REM Environment switches:
REM   NA_USE_EXPLICIT_ENV=1   force scripts\build-env.cmd (never call vcvarsall)
REM   NA_USE_EXPLICIT_ENV=0   force vcvarsall.bat
REM   unset                   auto-detect: use vcvarsall when it works,
REM                           otherwise fall back to build-env.cmd
REM
REM Pipeline:
REM   [0] environment assertions (cmake / ninja / cl(v143) / makensis / git)
REM   [1] toolchain environment (vcvarsall.bat or scripts\build-env.cmd)
REM   [2] cmake --preset <arch>[-debug]
REM   [3] cmake --build
REM   [4] noadime-dict build --no-trim (skipped with a warning when sources absent)
REM   [5] check-imports (import-table blacklist gate)
REM   [6] unit tests
REM   [7] package (optional, requires both x86 and x64 builds)

setlocal EnableExtensions

set "ROOT=%~dp0"
if "%ROOT:~-1%"=="\" set "ROOT=%ROOT:~0,-1%"
cd /d "%ROOT%"

set "ARCH=%~1"
if "%ARCH%"=="" set "ARCH=x64"
set "CFG=%~2"
if "%CFG%"=="" set "CFG=release"
set "NOPKG=%~3"

if /I not "%ARCH%"=="x64" if /I not "%ARCH%"=="x86" goto :BadUsage
if /I not "%CFG%"=="release" if /I not "%CFG%"=="debug" goto :BadUsage

set "PRESET=%ARCH%"
if /I "%CFG%"=="debug" set "PRESET=%ARCH%-debug"
set "BUILD_DIR=%ROOT%\build\%ARCH%"
set "OUT_DIR=%BUILD_DIR%\Release"
if /I "%CFG%"=="debug" set "OUT_DIR=%BUILD_DIR%\Debug"

echo ============================================================
echo  NoAdIME build  arch=%ARCH%  config=%CFG%
echo  root=%ROOT%
echo ============================================================

REM ---------------------------------------------------------------------------
REM [0] environment assertions
REM ---------------------------------------------------------------------------
echo.
echo [0] environment assertions

call :FindTool CMAKE_EXE cmake.exe
call :FindTool NINJA_EXE ninja.exe
call :FindTool GIT_EXE git.exe
call :FindTool MAKENSIS_EXE makensis.exe

if not defined CMAKE_EXE goto :NoCMake
if not defined NINJA_EXE goto :NoNinja
if not defined GIT_EXE goto :NoGit

for /f "usebackq delims=" %%v in (`"%CMAKE_EXE%" --version 2^>nul`) do (
    echo     cmake  : %%v
    goto :CmakeVersionDone
)
:CmakeVersionDone
for /f "usebackq delims=" %%v in (`"%NINJA_EXE%" --version 2^>nul`) do (
    echo     ninja  : %%v
    goto :NinjaVersionDone
)
:NinjaVersionDone
for /f "usebackq delims=" %%v in (`"%GIT_EXE%" --version 2^>nul`) do (
    echo     git    : %%v
    goto :GitVersionDone
)
:GitVersionDone
if defined MAKENSIS_EXE (
    for /f "usebackq delims=" %%v in (`"%MAKENSIS_EXE%" /VERSION 2^>nul`) do (
        echo     nsis   : %%v
        goto :NsisVersionDone
    )
) else (
    REM Inside a parenthesised block an unescaped ')' would close the block,
    REM so the round brackets in the message must be escaped with '^'.
    echo     nsis   : not installed ^(only needed for packaging: winget install NSIS.NSIS^)
)
:NsisVersionDone

call :FindVcVars
if defined VCVARSALL echo     vcvars : %VCVARSALL%
if not defined VCVARSALL echo     vcvars : not found (will try scripts\build-env.cmd)

REM ---------------------------------------------------------------------------
REM [1] decide how to prepare the toolchain environment
REM     vcvarsall.bat reads the registry through reg.exe. In sandboxes and slim CI
REM     containers that call can be blocked by policy, which aborts environment
REM     setup. build-env.cmd derives PATH/INCLUDE/LIB from the on-disk layout
REM     instead and never touches the registry.
REM ---------------------------------------------------------------------------
call :DecideEnvMode
if not defined ENVLINE goto :NoMSVC

REM ---------------------------------------------------------------------------
REM [2]..[6] generate a temporary child script and run it in the chosen env
REM ---------------------------------------------------------------------------
if not exist "%ROOT%\build" mkdir "%ROOT%\build"
set "SUBSCRIPT=%ROOT%\build\.na-build-%ARCH%.cmd"

> "%SUBSCRIPT%" echo @echo off
>> "%SUBSCRIPT%" echo setlocal EnableExtensions
>> "%SUBSCRIPT%" echo %ENVLINE%
>> "%SUBSCRIPT%" echo if errorlevel 1 (echo [ERROR] toolchain env setup failed ^& exit /b 1)
>> "%SUBSCRIPT%" echo where cl.exe ^>nul 2^>nul
>> "%SUBSCRIPT%" echo if errorlevel 1 (echo [ERROR] cl.exe not in PATH ^& exit /b 1)
>> "%SUBSCRIPT%" echo echo     cl     : %NA_CL_PROBE%
>> "%SUBSCRIPT%" echo echo.
>> "%SUBSCRIPT%" echo echo [2] cmake --preset %PRESET%
REM Ninja lives outside PATH on WinGet-only machines, and the preset does not pin
REM CMAKE_MAKE_PROGRAM, so pass it explicitly (documented CMake behaviour).
>> "%SUBSCRIPT%" echo "%CMAKE_EXE%" --preset %PRESET% "-DCMAKE_MAKE_PROGRAM=%NINJA_EXE%"
>> "%SUBSCRIPT%" echo if errorlevel 1 exit /b 1
>> "%SUBSCRIPT%" echo echo.
>> "%SUBSCRIPT%" echo echo [3] cmake --build "%BUILD_DIR%"
>> "%SUBSCRIPT%" echo "%CMAKE_EXE%" --build "%BUILD_DIR%"
>> "%SUBSCRIPT%" echo if errorlevel 1 exit /b 1
>> "%SUBSCRIPT%" echo echo.
>> "%SUBSCRIPT%" echo echo [4] dictionary build
>> "%SUBSCRIPT%" echo call "%ROOT%\scripts\build-dict.cmd" %ARCH% %CFG%
>> "%SUBSCRIPT%" echo if errorlevel 1 exit /b 1
>> "%SUBSCRIPT%" echo echo.
>> "%SUBSCRIPT%" echo echo [5] import-table gate
>> "%SUBSCRIPT%" echo call "%ROOT%\scripts\ci\check-imports.cmd" %ARCH% %CFG%
>> "%SUBSCRIPT%" echo if errorlevel 1 exit /b 1
>> "%SUBSCRIPT%" echo echo.
>> "%SUBSCRIPT%" echo echo [6] unit tests
>> "%SUBSCRIPT%" echo call "%ROOT%\scripts\ci\run-tests.cmd" %ARCH% %CFG%
>> "%SUBSCRIPT%" echo if errorlevel 1 exit /b 1
>> "%SUBSCRIPT%" echo exit /b 0

call "%SUBSCRIPT%"
set "RC=%ERRORLEVEL%"
if not "%RC%"=="0" (
    echo.
    echo [FAILED] pipeline exit code = %RC%
    exit /b %RC%
)

echo.
echo [OK] build finished: %OUT_DIR%
if /I "%NOPKG%"=="nopackage" exit /b 0
if not defined MAKENSIS_EXE exit /b 0
if not exist "%ROOT%\build\x86\Release\noadime-tsf-x86.dll" (
    echo [7] packaging skipped: run build.cmd x86 first
    exit /b 0
)
if not exist "%ROOT%\build\x64\Release\noadime-tsf-x64.dll" (
    echo [7] packaging skipped: run build.cmd x64 first
    exit /b 0
)
echo.
echo [7] building installer
call "%ROOT%\scripts\package.cmd"
exit /b %ERRORLEVEL%

REM ---------------------------------------------------------------------------
REM error exits
REM ---------------------------------------------------------------------------
:BadUsage
echo [ERROR] usage: build.cmd [x64^|x86] [release^|debug] [nopackage]
exit /b 1
:NoCMake
echo [ERROR] cmake.exe not found. Install CMake ^>= 3.21: winget install Kitware.CMake
exit /b 1
:NoNinja
echo [ERROR] ninja.exe not found. Install Ninja: winget install Ninja-build.Ninja
exit /b 1
:NoGit
echo [ERROR] git.exe not found. Dictionary fetch needs git: winget install Git.Git
exit /b 1
:NoMSVC
echo [ERROR] no usable toolchain: neither vcvarsall.bat nor scripts\build-env.cmd worked.
echo         Install the VS 2022 Build Tools C++ workload:
echo         winget install Microsoft.VisualStudio.2022.BuildTools --override "--add Microsoft.VisualStudio.Workload.VCTools --includeRecommended"
exit /b 1

REM ---------------------------------------------------------------------------
REM helper: choose the environment preparation method
REM   outputs ENVLINE     = the call line executed inside the child script
REM           NA_CL_PROBE = printable compiler identity (no cl parsing in child)
REM ---------------------------------------------------------------------------
:DecideEnvMode
set "ENVLINE="
set "NA_CL_PROBE=cl.exe MSVC v143 - exact version reported by CMake below"

if /I "%NA_USE_EXPLICIT_ENV%"=="1" goto :UseExplicit
if /I "%NA_USE_EXPLICIT_ENV%"=="0" goto :UseVcVars

REM Auto-detect: probe vcvarsall once in a CHILD process. Only when cl.exe becomes
REM visible do we use it, so a blocked reg.exe can never abort the whole build.
if not defined VCVARSALL goto :UseExplicit
set "PROBE=%ROOT%\build\.na-probe-%ARCH%.cmd"
> "%PROBE%" echo @echo off
>> "%PROBE%" echo call "%VCVARSALL%" %ARCH%
>> "%PROBE%" echo if errorlevel 1 exit /b 1
>> "%PROBE%" echo where cl.exe ^>nul 2^>nul
>> "%PROBE%" echo exit /b %%%%errorlevel%%%%
cmd /c "%PROBE%" >nul 2>&1
if not errorlevel 1 goto :UseVcVars
del /q "%PROBE%" >nul 2>nul
echo     warn   : vcvarsall.bat unusable (reg.exe is usually blocked by policy)
echo     warn   : falling back to scripts\build-env.cmd (derived from disk layout)
goto :UseExplicit

:UseVcVars
REM NOTE: no surrounding quotes -- `set "VAR=...""..."""` keeps the doubled quotes
REM verbatim (unlike call/command arguments), which produced call ""path"" and a
REM "The syntax of the command is incorrect." inside the child script.
set ENVLINE=call "%VCVARSALL%" %ARCH%
if not defined VCVARSALL set "ENVLINE="
goto :eof

:UseExplicit
set ENVLINE=call "%ROOT%\scripts\build-env.cmd" %ARCH%
goto :eof

REM ---------------------------------------------------------------------------
REM helper: tool discovery
REM ---------------------------------------------------------------------------
:FindTool
set "%~1="
for /f "usebackq delims=" %%p in (`where %~2 2^>nul`) do (
    set "%~1=%%p"
    goto :eof
)
set "WG_BASE=%LOCALAPPDATA%\Microsoft\WinGet\Packages"
if not exist "%WG_BASE%" goto :eof
for /f "usebackq delims=" %%p in (`dir /s /b "%WG_BASE%\%~2" 2^>nul`) do (
    set "%~1=%%p"
    goto :eof
)
goto :eof

:FindVcVars
set "VCVARSALL="
if exist "%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe" (
    for /f "usebackq delims=" %%i in (`"%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath 2^>nul`) do (
        if exist "%%i\VC\Auxiliary\Build\vcvarsall.bat" set "VCVARSALL=%%i\VC\Auxiliary\Build\vcvarsall.bat"
    )
)
if defined VCVARSALL goto :eof
for %%e in (BuildTools Community Professional Enterprise Preview) do (
    if not defined VCVARSALL if exist "%ProgramFiles%\Microsoft Visual Studio\2022\%%e\VC\Auxiliary\Build\vcvarsall.bat" set "VCVARSALL=%ProgramFiles%\Microsoft Visual Studio\2022\%%e\VC\Auxiliary\Build\vcvarsall.bat"
    if not defined VCVARSALL if exist "%ProgramFiles(x86)%\Microsoft Visual Studio\2022\%%e\VC\Auxiliary\Build\vcvarsall.bat" set "VCVARSALL=%ProgramFiles(x86)%\Microsoft Visual Studio\2022\%%e\VC\Auxiliary\Build\vcvarsall.bat"
)
goto :eof
