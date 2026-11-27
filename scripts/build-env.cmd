@echo off
REM SPDX-License-Identifier: GPL-3.0-only
REM NoAdIME - explicit MSVC/SDK environment setup (cmd wrapper)
REM
REM usage (must be CALLed, otherwise the variables do not stay in the caller):
REM   call scripts\build-env.cmd x64
REM
REM Calls scripts\build-env.ps1 to get "NAME=VALUE" lines and sets them one by one.
REM Never reads the registry and never runs reg.exe, so it works in sandboxes / CI.

setlocal EnableExtensions DisableDelayedExpansion

set "NA_ARCH=%~1"
if "%NA_ARCH%"=="" set "NA_ARCH=x64"

if /I not "%NA_ARCH%"=="x64" if /I not "%NA_ARCH%"=="x86" (
    echo [build-env] ERROR: unsupported arch "%NA_ARCH%" ^(expected x64 or x86^)
    endlocal
    exit /b 2
)

set "NA_PS1=%~dp0build-env.ps1"
if not exist "%NA_PS1%" (
    echo [build-env] ERROR: missing "%~dp0build-env.ps1"
    endlocal
    exit /b 1
)

set "NA_PS=powershell.exe"
where powershell.exe >nul 2>nul
if errorlevel 1 (
    echo [build-env] ERROR: powershell.exe not found
    endlocal
    exit /b 1
)

REM Collect every "NAME=VALUE" line into a temp file, then apply them one by one.
REM We avoid `for /f` over the helper output on purpose: piping spawns an extra
REM cmd.exe instance and interacts badly with machine security policy.
set "NA_ENVFILE=%TEMP%\na-env-%RANDOM%%RANDOM%.txt"
"%NA_PS%" -NoProfile -NonInteractive -ExecutionPolicy Bypass -File "%NA_PS1%" -Arch %NA_ARCH% > "%NA_ENVFILE%" 2>nul
if errorlevel 1 (
    echo [build-env] ERROR: build-env.ps1 failed -^> run it directly to see the reason:
    echo              powershell -NoProfile -ExecutionPolicy Bypass -File "%NA_PS1%" -Arch %NA_ARCH%
    if exist "%NA_ENVFILE%" del /q "%NA_ENVFILE%" >nul 2>nul
    endlocal
    exit /b 1
)

for /f "usebackq delims=" %%L in ("%NA_ENVFILE%") do call :ApplyLine "%%L"
del /q "%NA_ENVFILE%" >nul 2>nul

if not defined VCToolsInstallDir (
    echo [build-env] ERROR: VCToolsInstallDir was not set
    endlocal
    exit /b 1
)

endlocal & (
    set "PATH=%PATH%"
    set "INCLUDE=%INCLUDE%"
    set "LIB=%LIB%"
    set "LIBPATH=%LIBPATH%"
    set "VCToolsInstallDir=%VCToolsInstallDir%"
    set "VCINSTALLDIR=%VCINSTALLDIR%"
    set "WindowsSdkDir=%WindowsSdkDir%"
    set "WindowsSDKVersion=%WindowsSDKVersion%"
    set "UCRTVersion=%UCRTVersion%"
    set "WindowsSdkBinPath=%WindowsSdkBinPath%"
    set "WindowsSdkVerBinPath=%WindowsSdkVerBinPath%"
    set "VSCMD_ARG_HOST_ARCH=%VSCMD_ARG_HOST_ARCH%"
    set "VSCMD_ARG_TGT_ARCH=%VSCMD_ARG_TGT_ARCH%"
    set "Platform=%Platform%"
)
exit /b 0

:ApplyLine
REM %~1 looks like NAME=VALUE; set "NAME=VALUE" assigns the whole string verbatim.
set "%~1"
goto :eof
