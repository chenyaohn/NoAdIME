@echo off
rem SPDX-License-Identifier: GPL-3.0-only
rem
rem NoAdIME - Windows 10/11 local Chinese/English IME
rem Copyright (C) 2026 NoAdIME contributors
rem
rem Optional Authenticode signing (P0-56). No certificate -> skip, never fail the build.
setlocal
set "ROOT=%~dp0.."
pushd "%ROOT%" || exit /b 1

set "CERT=%~1"
if "%CERT%"=="" set "CERT=%NA_SIGN_CERT%"

if "%CERT%"=="" (
    echo [sign] no certificate configured; skipping signing.
    popd & exit /b 0
)
if not exist "%CERT%" (
    echo [sign] warning: certificate "%CERT%" not found; skipping signing.
    popd & exit /b 0
)

set "TIMESTAMP=http://timestamp.digicert.com"
for %%F in (
    "build\payload\noadime-tsf-x64.dll"
    "build\payload\noadime-tsf-x86.dll"
    "build\payload\noadime-reg-x64.exe"
    "build\payload\noadime-reg-x86.exe"
    "build\payload\noadime-dict-x64.exe"
) do (
    if exist "%%~F" (
        echo [sign] signing %%~F
        signtool sign /fd SHA256 /a /f "%CERT%" /tr "%TIMESTAMP%" /td SHA256 "%%~F"
    )
)

popd
exit /b 0
