@echo off
rem SPDX-License-Identifier: GPL-3.0-only
rem
rem NoAdIME - Windows 10/11 local Chinese/English IME
rem Copyright (C) 2026 NoAdIME contributors
rem
rem Build and run the performance measurement tool (tools\bench).
rem
rem This is a DEVELOPMENT tool: it is not part of the installer and never ships.
rem It measures load cost, per-query latency distribution and memory footprint of a
rem real main.dict through the same production path the TSF DLL uses
rem (EngineHost::EnsureLoaded + QueryService::Query).
rem
rem Usage:
rem   scripts\bench.cmd [x64|x86] [--dict <path>] [--scheme <path>]
rem                     [--codes <file>] [--iterations N] [--sweep]
rem
rem Defaults: arch x64, --dict build\dict\main.dict,
rem           --scheme <dir-of-dict>\scheme.bin, 20 built-in common codes, 200 rounds.
rem
rem Requirements: Release libs must exist (run build.cmd <arch> release first).
rem
rem All text in this file must stay pure ASCII: cmd.exe decodes batch files with the
rem OEM code page, so non-ASCII bytes can be mis-parsed into command separators.
setlocal EnableDelayedExpansion
set "ROOT=%~dp0.."
pushd "%ROOT%" || exit /b 1

set "ARCH=x64"
if /i "%~1"=="x64" (
    set "ARCH=x64"
    shift
)
if /i "%~1"=="x86" (
    set "ARCH=x86"
    shift
)

rem ---- split our own flags from the ones forwarded to the tool --------------
set "TOOLARGS="
set "HASDICT="
:Loop
if "%~1"=="" goto :LoopDone
if /i "%~1"=="--dict" set "HASDICT=1"
set "TOOLARGS=!TOOLARGS! "%~1""
shift
goto :Loop
:LoopDone

if not defined HASDICT (
    set "TOOLARGS=!TOOLARGS! "--dict" "build\dict\main.dict""
    if not exist "build\dict\main.dict" (
        echo [bench] error: build\dict\main.dict not found.
        echo [bench]        run: build.cmd %ARCH% release   ^(its step [4] builds the dict^)
        popd ^& exit /b 1
    )
)

rem ---- prerequisites ------------------------------------------------------
if not exist "build\%ARCH%\lib\noadime-core.lib" (
    echo [bench] error: build\%ARCH%\lib\noadime-core.lib not found.
    echo [bench]        run: build.cmd %ARCH% release
    popd ^& exit /b 1
)
if not exist "build\%ARCH%\lib\noadime-common.lib" (
    echo [bench] error: build\%ARCH%\lib\noadime-common.lib not found.
    echo [bench]        run: build.cmd %ARCH% release
    popd ^& exit /b 1
)

rem ---- build --------------------------------------------------------------
call "%ROOT%\scripts\build-env.cmd" >nul 2>nul
if errorlevel 1 (
    echo [bench] error: cannot prepare the MSVC environment.
    popd ^& exit /b 1
)

if not exist "build\bench" mkdir "build\bench"
echo [bench] compiling tools\bench\bench_main.cpp for %ARCH% ...
cl /nologo /std:c++20 /utf-8 /EHsc /O2 /MT /W4 /WX /DNOMINMAX /DUNICODE /D_UNICODE ^
   /I src /Fo"build\bench\\" /Fe"build\bench\noa-bench-%ARCH%.exe" ^
   tools\bench\bench_main.cpp ^
   "build\%ARCH%\lib\noadime-core.lib" "build\%ARCH%\lib\noadime-common.lib" ^
   ole32.lib psapi.lib advapi32.lib shlwapi.lib pathcch.lib shell32.lib
if errorlevel 1 (
    echo [bench] error: compile failed.
    popd ^& exit /b 1
)

rem ---- run ----------------------------------------------------------------
echo [bench] running build\bench\noa-bench-%ARCH%.exe !TOOLARGS!
echo.
build\bench\noa-bench-%ARCH%.exe !TOOLARGS!
set "RC=!ERRORLEVEL!"
popd
exit /b !RC!
