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
set "TIMESTAMP=http://timestamp.digicert.com"

set "CERT=%~1"
if "%CERT%"=="" set "CERT=%NA_SIGN_CERT%"

set "CERT_THUMB=%~2"
if "%CERT_THUMB%"=="" set "CERT_THUMB=%NA_SIGN_CERT_THUMBPRINT%"

if not "%CERT_THUMB%"=="" goto :HaveStoreSigner
if "%CERT%"=="" goto :DiscoverStoreSigner
if not exist "%CERT%" goto :DiscoverStoreSigner
set "SIGN_MODE=pfx"
goto :Sign

:DiscoverStoreSigner
rem Prefer the local non-exportable code-signing certificate when configured in
rem Cert:\CurrentUser\My. The thumbprint stays outside the public repository.
for /f "usebackq delims=" %%T in (`powershell.exe -NoProfile -NonInteractive -ExecutionPolicy Bypass -File "%~dp0find-code-signing-cert.ps1"`) do (
    if not defined CERT_THUMB set "CERT_THUMB=%%T"
)
if not "%CERT_THUMB%"=="" goto :HaveStoreSigner

if not "%CERT%"=="" if not exist "%CERT%" (
    echo [sign] warning: certificate "%CERT%" not found; skipping signing.
    popd & exit /b 0
)

if "%CERT%"=="" (
    echo [sign] no certificate configured; skipping signing.
    popd & exit /b 0
)
set "SIGN_MODE=pfx"
goto :Sign

:HaveStoreSigner
set "SIGN_MODE=store"

:Sign
set "SIGNTOOL=%NA_SIGNTOOL%"
if not "%SIGNTOOL%"=="" goto :HaveSignTool
for %%P in (signtool.exe) do if not "%%~$PATH:P"=="" set "SIGNTOOL=%%~$PATH:P"
if not "%SIGNTOOL%"=="" goto :HaveSignTool

set "PF86=%ProgramFiles(x86)%"
if not defined PF86 set "PF86=%ProgramFiles%"
rem Keep probing after the first match: where can return arm64 before the
rem compatible x86/x64 tools. The final match is generally the x86 binary,
rem which can sign both x86 and x64 PE files.
for /f "delims=" %%S in ('where /r "%PF86%\Windows Kits\10\bin" signtool.exe 2^>nul') do set "SIGNTOOL=%%S"

:HaveSignTool
if not "%SIGNTOOL%"=="" if exist "%SIGNTOOL%" goto :SignFiles
echo [sign] error: signtool.exe not found. Install the Windows SDK or set NA_SIGNTOOL.
popd & exit /b 1

:SignFiles
for %%F in (
    "build\payload\noadime-tsf-x64.dll"
    "build\payload\noadime-tsf-x86.dll"
    "build\payload\noadime-reg-x64.exe"
    "build\payload\noadime-reg-x86.exe"
    "build\payload\noadime-dict-x64.exe"
    "build\payload\noadime-settings.exe"
    "dist\NoAdIME-*-setup.exe"
) do (
    if exist "%%~F" (
        echo [sign] signing %%~F
        if /i "%SIGN_MODE%"=="store" (
            "%SIGNTOOL%" sign /fd SHA256 /sha1 "%CERT_THUMB%" /tr "%TIMESTAMP%" /td SHA256 "%%~F"
        ) else (
            "%SIGNTOOL%" sign /fd SHA256 /a /f "%CERT%" /tr "%TIMESTAMP%" /td SHA256 "%%~F"
        )
        if errorlevel 1 popd & exit /b 1
    )
)

popd
exit /b 0
