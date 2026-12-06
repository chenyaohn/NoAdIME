@echo off
rem SPDX-License-Identifier: GPL-3.0-only
rem
rem NoAdIME - Windows 10/11 local Chinese/English IME
rem Copyright (C) 2026 NoAdIME contributors
rem
rem Run the self-hosted unit tests (tests\noadime-tests-<arch>.exe). Exit code is the verdict.
rem Scenarios that cannot run (no MSVC toolchain / not built) must report SKIP, never fake a pass.
setlocal
set "ROOT=%~dp0..\.."
pushd "%ROOT%" || exit /b 1

set "ARCH=%~1"
if "%ARCH%"=="" set "ARCH=x64"
set "CFG=%~2"
if "%CFG%"=="" set "CFG=release"
if /I "%CFG%"=="debug" (set "CFGDIR=Debug") else (set "CFGDIR=Release")

set "EXE=%ROOT%\build\%ARCH%\%CFGDIR%\noadime-tests-%ARCH%.exe"
if not exist "%EXE%" (
    echo SKIP: %EXE% not found ^(toolchain or build missing^)
    popd & exit /b 0
)

"%EXE%"
set "RC=%ERRORLEVEL%"
if not "%RC%"=="0" (
    echo [run-tests] RESULT: FAIL ^(exit code %RC%^)
    rem cmd.exe truncates some negative NTSTATUS values (e.g. 0xC0000142) when they
    rem are passed to exit /b, producing a false zero. Normalize to a stable failure.
    popd & exit /b 1
)
echo [run-tests] RESULT: PASS
popd
exit /b 0
