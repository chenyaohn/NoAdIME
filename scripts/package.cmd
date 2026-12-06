@echo off
rem SPDX-License-Identifier: GPL-3.0-only
rem
rem NoAdIME - Windows 10/11 local Chinese/English IME
rem Copyright (C) 2026 NoAdIME contributors
rem
rem Assemble build\payload from installer\payload.list, then run makensis.
rem Size accounting (A2 criterion 1) is printed here: real program + dictionary size.
setlocal EnableDelayedExpansion
set "ROOT=%~dp0.."
pushd "%ROOT%" || exit /b 1

set "PAYLOAD=%ROOT%\build\payload"
if exist "%PAYLOAD%" rmdir /s /q "%PAYLOAD%"
mkdir "%PAYLOAD%" 2>nul
mkdir "%PAYLOAD%\dict" 2>nul

set "MISSING=0"
set "EXPECTED=0"
set "COPIED=0"
rem payload.list uses `;` as its comment marker (NSIS style), not `#`. Both are skipped here:
rem eol=; drops semicolon lines inside for /f, and the `#` prefix is checked explicitly.
rem Only `|` is a delimiter, so a comment line is not split into fields -- it simply
rem becomes a bogus "source path", which shows up as a wall of
rem "warning: missing ; ..." noise that hides the real missing file.
rem
rem PAYLOAD.LIST MUST BE CRLF. With LF-only line endings, `for /f` silently reads only
rem part of the file -- no error, no warning, just fewer iterations. That is the worst
rem possible failure here: the loop body never runs for the dropped lines, so neither
rem the `missing` branch nor the `copy` branch fires, and the installer gets built with
rem an incomplete payload. It already happened once: 6 of 14 files vanished, including
rem both reghelpers and noadime-dict.exe -- i.e. an IME that installs but cannot
rem register. The EXPECTED/COPIED comparison below is the guard, keep it.
for /f "usebackq eol=; tokens=1,2 delims=|" %%A in ("%ROOT%\installer\payload.list") do (
    set "SRC=%%A"
    set "DST=%%B"
    if not "!SRC!"=="" (
        if not "!SRC:~0,1!"=="#" (
            set /a EXPECTED+=1
            if not exist "%ROOT%\!SRC!" (
                echo [package] warning: missing !SRC! ^(skipped^)
                set "MISSING=1"
            ) else (
                copy /y "%ROOT%\!SRC!" "%PAYLOAD%\!DST!" >nul
                if errorlevel 1 (
                    echo [package] error: copy failed: !SRC! -^> !DST!
                ) else (
                    set /a COPIED+=1
                )
            )
        )
    )
)

rem ---- payload gate: refuse to build an incomplete installer ------------------
if not "!EXPECTED!"=="!COPIED!" (
    echo [package] error: payload incomplete - manifest lists !EXPECTED! files, copied !COPIED!.
    echo [package]        Most likely cause: installer\payload.list has LF-only line endings.
    echo [package]        for /f drops lines silently in that case. Convert it to CRLF.
    popd & exit /b 1
)
if "!MISSING!"=="1" (
    echo [package] error: payload incomplete, refusing to build. Run scripts\build-all.cmd first.
    popd & exit /b 1
)

rem ---- payload shape gate ---------------------------------------------------
rem installer\install-commit.nsh [C3] moves each payload subdirectory explicitly,
rem because NSIS has no built-in recursive copy and we refuse to bet on
rem CopyFiles' behaviour. If payload gains a new subdirectory and [C3] is not
rem updated, those files get staged and then wiped together with .staging -
rem with no error anywhere. Fail the build here instead: a red build is cheap,
rem a silently incomplete install is not.
set "SUBDIRS="
for /d %%D in ("%PAYLOAD%\*") do (
    if defined SUBDIRS (set "SUBDIRS=!SUBDIRS!,%%~nxD") else (set "SUBDIRS=%%~nxD")
)
if /i not "!SUBDIRS!"=="dict" (
    echo [package] error: payload subdirectories are "!SUBDIRS!" but install-commit.nsh only moves dict.
    echo [package]        Update [C3] in installer\install-commit.nsh and this check together.
    popd & exit /b 1
)

if not exist "%ROOT%\build\dict\main.dict" (
    echo [package] error: build\dict\main.dict missing. Run scripts\build-dict.cmd first.
    popd & exit /b 1
)

rem ---- size accounting (not a gate, A2) -------------------------------------
echo [package] size report:
for %%F in ("%PAYLOAD%\noadime-tsf-x64.dll" "%PAYLOAD%\noadime-tsf-x86.dll" "%PAYLOAD%\dict\main.dict" "%PAYLOAD%\dict\scheme.bin") do (
    if exist "%%~F" (
        for %%S in ("%%~F") do echo     %%~nxS = %%~zS bytes
    )
)

rem ---- NSIS -----------------------------------------------------------------
rem Probe order: %MAKENSIS% override, then ProgramFiles(x86), then ProgramFiles, then PATH.
rem Never assume PATH: WinGet and manual installs both put makensis.exe under
rem Program Files only, so `where makensis` alone is not enough detection.
rem Every miss is echoed, so a failure lists exactly what was tried -- a bare
rem "not found" costs the next person the same debugging round we already paid.
rem
rem NOTE (trap that already bit us once): %ProgramFiles(x86)% CONTAINS parentheses.
rem Expanding it inside an `if ( ... )` block closes the block early and cmd dies with
rem "\\NSIS\\makensis.exe was unexpected at this time". So it is copied into PF86/PF64
rem here, outside any block, and the probing below uses plain goto -- no parenthesised
rem blocks around those paths at all.
set "PF86=%ProgramFiles(x86)%"
if not defined PF86 set "PF86=%ProgramFiles%"
set "PF64=%ProgramFiles%"

if defined MAKENSIS goto :HaveMakensis
if not exist "%PF86%\NSIS\makensis.exe" goto :MissPF86
set "MAKENSIS=%PF86%\NSIS\makensis.exe"
goto :HaveMakensis

:MissPF86
echo [package]   miss: %PF86%\NSIS\makensis.exe
if not exist "%PF64%\NSIS\makensis.exe" goto :MissPF64
set "MAKENSIS=%PF64%\NSIS\makensis.exe"
goto :HaveMakensis

:MissPF64
echo [package]   miss: %PF64%\NSIS\makensis.exe
for %%P in (makensis.exe) do if not "%%~$PATH:P"=="" set "MAKENSIS=%%~$PATH:P"
if defined MAKENSIS goto :HaveMakensis
echo [package]   miss: PATH - no makensis.exe on PATH
echo [package] error: makensis not found. Install NSIS 3.x, or set MAKENSIS to the full path.
popd & exit /b 1

:HaveMakensis
rem No parenthesised block here on purpose: %MAKENSIS% is usually
rem "C:\Program Files (x86)\NSIS\makensis.exe" and its "(x86)" would close the
rem block header early, killing the script with "was unexpected at this time".
if exist "%MAKENSIS%" goto :MakensisOk
echo [package] error: MAKENSIS=%MAKENSIS% does not exist.
popd & exit /b 1

:MakensisOk
echo [package] makensis = %MAKENSIS%

if not exist "%ROOT%\dist" mkdir "%ROOT%\dist"
pushd "%ROOT%\installer"
"%MAKENSIS%" /V2 "noadime.nsi"
set "RC=%ERRORLEVEL%"
popd

if not "%RC%"=="0" (
    echo [package] error: makensis failed with code %RC%.
    popd & exit /b 1
)

call "%ROOT%\scripts\sign.cmd"
echo [package] ok: %ROOT%\dist\NoAdIME-1.1.0-setup.exe
popd
exit /b 0
