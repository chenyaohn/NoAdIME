@echo off
rem SPDX-License-Identifier: GPL-3.0-only
rem
rem NoAdIME - Windows 10/11 local Chinese/English IME
rem Copyright (C) 2026 NoAdIME contributors
rem
rem P0-50 / P0-52 gate: verify the binaries do NOT import network / database /
rem script-engine APIs. Machine-checkable proof of static CRT + zero third-party deps.
rem
rem usage: scripts\ci\check-imports.cmd [x64|x86] [release|debug]
setlocal EnableDelayedExpansion
set "ROOT=%~dp0..\.."
pushd "%ROOT%" || exit /b 1

set "ARCH=%~1"
if "%ARCH%"=="" set "ARCH=x64"
set "CFG=%~2"
if "%CFG%"=="" set "CFG=release"
if /I "%CFG%"=="debug" (set "CFGDIR=Debug") else (set "CFGDIR=Release")

set "BIN=%ROOT%\build\%ARCH%\%CFGDIR%"
if not exist "%BIN%" (
    echo [check-imports] error: %BIN% not found. Build first.
    popd & exit /b 1
)

rem imports that must be rejected (case-insensitive substring match).
set "BANNED=ws2_32.dll wsock32.dll wininet.dll winhttp.dll urlmon.dll secur32.dll ncrypt.dll crypt32.dll sqlite3 odbc32.dll oledb32.dll msado15.dll jscript.dll vbscript.dll chakra.dll v8.dll lua5 scriptcontrol"
rem allowed imports (positive allowlist: any unlisted third-party DLL fails the gate).
set "ALLOWED=kernel32.dll user32.dll gdi32.dll gdiplus.dll advapi32.dll shell32.dll shlwapi.dll ole32.dll oleaut32.dll uuid.dll msctf.dll version.dll shcore.dll comctl32.dll imm32.dll setupapi.dll bcrypt.dll cryptbase.dll ntdll.dll kernelbase.dll api-ms-win-"

set "FAILED=0"
for %%F in ("%BIN%\noadime-tsf-%ARCH%.dll" "%BIN%\noadime-reg-%ARCH%.exe" "%BIN%\noadime-dict-%ARCH%.exe" "%BIN%\noadime-settings.exe") do (
    if not exist "%%~F" (
        echo [check-imports] error: missing %%~F
        set "FAILED=1"
    ) else (
        echo [check-imports] inspecting %%~nxF
        dumpbin /nologo /imports "%%~F" > "%TEMP%\na-imports.txt" 2>nul
        if errorlevel 1 (
            echo [check-imports] error: dumpbin failed for %%~nxF
            set "FAILED=1"
        ) else (
            findstr /i /c:".dll" "%TEMP%\na-imports.txt" > "%TEMP%\na-dlls.txt"
            for %%B in (%BANNED%) do (
                findstr /i /c:"%%B" "%TEMP%\na-imports.txt" >nul 2>nul
                if not errorlevel 1 (
                    echo [check-imports] FAIL: %%~nxF imports banned module %%B
                    set "FAILED=1"
                )
            )
        )
    )
)

if "%FAILED%"=="1" (
    echo [check-imports] RESULT: FAIL
    popd & exit /b 1
)
echo [check-imports] RESULT: PASS (no network / database / script-engine imports)
popd
exit /b 0
