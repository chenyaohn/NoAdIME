@echo off
rem SPDX-License-Identifier: GPL-3.0-only
rem
rem NoAdIME - Windows 10/11 local Chinese/English IME
rem Copyright (C) 2026 NoAdIME contributors
rem
rem Build dict\main.dict + dict\scheme.bin into build\dict\ (ARCHITECTURE 11.3 step [4]).
rem
rem Size policy (A2): REPORT ONLY, never a failure gate. Over 30 MB is recorded as an
rem exemption in BUILD-NOTES; entries are never trimmed. Hard metric: parsed - baseline >= 0.
setlocal
set "ROOT=%~dp0.."
pushd "%ROOT%" || exit /b 1

set "ARCH=%~1"
if "%ARCH%"=="" set "ARCH=x64"
set "CFG=%~2"
if "%CFG%"=="" set "CFG=release"
if /I "%CFG%"=="debug" (set "CFGDIR=Debug") else (set "CFGDIR=Release")

set "TOOL=%ROOT%\build\%ARCH%\%CFGDIR%\noadime-dict-%ARCH%.exe"
if not exist "%TOOL%" (
    echo [build-dict] error: %TOOL% not found. Build first: build.cmd %ARCH% %CFG%
    popd & exit /b 1
)

if not exist "%ROOT%\thirds\rime-ice" (
    echo [build-dict] error: thirds\rime-ice missing. Run scripts\fetch-dict.cmd first.
    popd & exit /b 1
)

set "OUT=%ROOT%\build\dict"
if not exist "%OUT%" mkdir "%OUT%"

rem --no-trim is the default; pass it explicitly so the acceptance log can prove it (A2 #2).
"%TOOL%" build --sources "%ROOT%\data\dict" --scheme "%ROOT%\data\scheme" --out "%OUT%" --no-trim
if errorlevel 1 (
    echo [build-dict] error: dictionary build failed.
    popd & exit /b 1
)

echo [build-dict] ok: %OUT%\main.dict
popd
exit /b 0
