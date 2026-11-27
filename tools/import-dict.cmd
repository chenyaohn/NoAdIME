@echo off
rem SPDX-License-Identifier: GPL-3.0-only
rem
rem NoAdIME - Windows 10/11 local Chinese/English IME
rem Copyright (C) 2026 NoAdIME contributors
rem
rem Drag-and-drop entry point (Q-2 / ARCHITECTURE 6.4): drop a dictionary file here.
rem Behaviour:
rem   1. preview first (four counters + first error), then require "y" to confirm;
rem   2. only after confirmation is user.dict atomically replaced; on failure it stays intact;
rem   3. a running IME receives the reload notification, no restart needed.
setlocal
set "ROOT=%~dp0.."
set "INPUT=%~1"

if "%INPUT%"=="" (
    echo Usage: drag a dictionary file onto import-dict.cmd
    echo        or: import-dict.cmd "D:\path\to\dict.txt"
    exit /b 1
)

set "TOOL="
for %%A in (x64 x86) do (
    if exist "%ROOT%\noadime-dict-%%A.exe" set "TOOL=%ROOT%\noadime-dict-%%A.exe"
)
if "%TOOL%"=="" (
    if exist "%ROOT%\..\build\x64\Release\noadime-dict-x64.exe" (
        set "TOOL=%ROOT%\..\build\x64\Release\noadime-dict-x64.exe"
    )
)
if "%TOOL%"=="" (
    echo error: noadime-dict-*.exe not found next to this script.
    exit /b 1
)

"%TOOL%" import "%INPUT%"
set "RC=%ERRORLEVEL%"
if not "%RC%"=="0" (
    echo.
    echo Import failed with exit code %RC% ^(see data\logs\noadime.log^).
)
exit /b %RC%
