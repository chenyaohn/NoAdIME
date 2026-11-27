@echo off
rem SPDX-License-Identifier: GPL-3.0-only
rem
rem NoAdIME - Windows 10/11 local Chinese/English IME
rem Copyright (C) 2026 NoAdIME contributors
rem
rem Fetch the upstream dictionary sources at PINNED commits into thirds\ (A2).
rem
rem Why the commit is pinned: the A2 acceptance metric is "parsed - entry_baseline >= 0".
rem Tracking a branch would keep the log looking fine while the dictionary quietly shrinks.
rem
rem Why SHA-256 is pinned too (and this is not optional):
rem   "file exists" is NOT evidence that the file is complete. A download that was
rem   interrupted halfway leaves a truncated file behind; the next run sees it, thinks
rem   it is already there, and feeds it straight into the build. The build then reports a
rem   smaller `parsed` -- invisible whenever entry_baseline is still the placeholder 0.
rem   So readiness is decided by SHA-256 + byte count, never by existence. A mismatch is
rem   repaired in place by re-downloading that one file; after MAXROUND failed rounds the
rem   script exits 1 AND deletes the bad file, so nothing downstream can consume it.
rem
rem Every acquisition route ends in the same verification, so a wrong `git checkout` and
rem a half-finished download are caught by exactly the same check.
rem
rem Flow:
rem   [1] verify all three files already on disk  -> done (repairs PROVENANCE.txt)
rem   [2] cn_dicts\ exists but something is off   -> repair just the bad files
rem   [3] nothing on disk, git available          -> clone + checkout the pinned commit
rem   [4] nothing on disk, no git                 -> download the three files by raw URL
rem
rem All text in this file must stay pure ASCII: cmd.exe decodes batch files with the OEM
rem code page, so non-ASCII bytes can be mis-parsed into command separators.
setlocal EnableDelayedExpansion
set "ROOT=%~dp0.."
pushd "%ROOT%" || exit /b 1

if not exist "thirds" mkdir "thirds"

rem ---- rime-ice (primary source: base / 8105 / others) ----------------------
set "REPO=https://github.com/iDvel/rime-ice.git"
set "COMMIT=927e1cf1d3eeb9bf4be85e3f684dba4dd485b6f6"
set "DEST=thirds\rime-ice"
set "RAWBASE=https://raw.githubusercontent.com/iDvel/rime-ice/%COMMIT%/cn_dicts"
set "MODE=none"
set "MISSING="

rem ---- expected fingerprints at the pinned commit ---------------------------
rem Re-pinning upstream requires changing BOTH the commit and these three hashes
rem together. Changing only one of them makes this script fail loudly -- by design.
set "H_BASE=c1f07daa4680a437a04169211e4a80b19923fd61cff322753d3ee98a7e1bffc8"
set "H_8105=1f9a42b91dea6982baee2551981780271aeffd78876662b9c9f324e56b37b120"
set "H_OTHERS=c7475d773e619f61b88d47fa8ec789aba02aa0d1c98edaed309e53487b048b32"
set "S_BASE=16609062"
set "S_8105=115728"
set "S_OTHERS=17454"
set "MAXROUND=5"

call :CheckCached
if "%MODE%"=="cached" goto :Report

if not exist "%DEST%\cn_dicts" goto :FreshDownload
rem Same shas as a fresh fetch, but we only re-pull the files that are actually off.
set "MODE=repair"
goto :EnsureAll

:FreshDownload
call :TryGit
if "%MODE%"=="git" goto :EnsureAll
if not exist "%DEST%\cn_dicts" mkdir "%DEST%\cn_dicts"
set "MODE=raw"
goto :EnsureAll

rem ===========================================================================
:EnsureAll
rem Single verification point for every route above.
for %%N in (base 8105 others) do call :EnsureFile %%N
if not "%MISSING%"=="" (
    echo [fetch-dict] error: one or more sources failed verification; aborting.
    echo [fetch-dict] a truncated dictionary source would silently shrink `parsed`,
    echo [fetch-dict] so the build must not continue with it.
    popd & exit /b 1
)

:Report
call :WriteProvenance
echo [fetch-dict] ok: rime-ice @ %COMMIT% via %MODE%
popd
exit /b 0

rem ===========================================================================
:CheckCached
rem [1] cached: ready means "content matches", not "file exists".
set "CACHED=1"
for %%N in (base 8105 others) do call :VerifyOne %%N
if "!CACHED!"=="1" (
    set "MODE=cached"
    exit /b 0
)
exit /b 0

:VerifyOne
call :ResolveExpected %~1
set "OUT=%DEST%\cn_dicts\%~1.dict.yaml"
call :ActualHash "%OUT%"
call :ActualSize "%OUT%"
if /i "!ACT_H!"=="!EXP_H!" if "!ACT_S!"=="!EXP_S!" exit /b 0
set "CACHED="
echo [fetch-dict] not usable: %~1.dict.yaml  have !ACT_H! / !ACT_S! bytes  want !EXP_H! / !EXP_S! bytes
exit /b 0

rem ===========================================================================
:EnsureFile
rem Verify one file; on mismatch delete + re-download, up to MAXROUND rounds.
call :ResolveExpected %~1
set "NAME=%~1"
set "OUT=%DEST%\cn_dicts\%NAME%.dict.yaml"
call :ActualHash "%OUT%"
call :ActualSize "%OUT%"
if /i "!ACT_H!"=="!EXP_H!" if "!ACT_S!"=="!EXP_S!" (
    echo [fetch-dict] verified %NAME%.dict.yaml  !ACT_S! bytes
    exit /b 0
)
where curl >nul 2>nul
if errorlevel 1 goto :EnsureFail
set /a ROUND=0
:EnsureRetry
set /a ROUND+=1
if !ROUND! GTR %MAXROUND% goto :EnsureFail
echo [fetch-dict] %NAME%.dict.yaml mismatch (have !ACT_H! / !ACT_S! bytes, want !EXP_H! / !EXP_S! bytes), round !ROUND! ...
rem Resuming onto a file that is already long enough is pointless: drop it first.
if !ACT_S! GEQ !EXP_S! del /q "%OUT%" >nul 2>nul
curl -fsSL -C - -o "%OUT%" "%RAWBASE%/%NAME%.dict.yaml"
if errorlevel 1 (
    rem Some proxies ignore Range and answer 200 with the whole body appended after
    rem the partial bytes; in that case the retry must start from an empty file.
    del /q "%OUT%" >nul 2>nul
    curl -fsSL -o "%OUT%" "%RAWBASE%/%NAME%.dict.yaml"
)
call :ActualHash "%OUT%"
call :ActualSize "%OUT%"
if /i "!ACT_H!"=="!EXP_H!" if "!ACT_S!"=="!EXP_S!" (
    echo [fetch-dict] verified %NAME%.dict.yaml  !ACT_S! bytes
    exit /b 0
)
goto :EnsureRetry

:EnsureFail
echo [fetch-dict] error: %NAME%.dict.yaml does not match the pinned fingerprint.
echo [fetch-dict]   expected: !EXP_H!  !EXP_S! bytes
echo [fetch-dict]   actual  : !ACT_H!  !ACT_S! bytes
rem Never leave a bad source on disk: the next run would treat it as ready.
del /q "%OUT%" >nul 2>nul
set "MISSING=1"
exit /b 0

rem ===========================================================================
:ResolveExpected
rem Sets EXP_H / EXP_S for %1 (base | 8105 | others).
set "EXP_H="
set "EXP_S="
if /i "%~1"=="base" (
    set "EXP_H=%H_BASE%"
    set "EXP_S=%S_BASE%"
    exit /b 0
)
if /i "%~1"=="8105" (
    set "EXP_H=%H_8105%"
    set "EXP_S=%S_8105%"
    exit /b 0
)
if /i "%~1"=="others" (
    set "EXP_H=%H_OTHERS%"
    set "EXP_S=%S_OTHERS%"
    exit /b 0
)
exit /b 0

:ActualHash
rem Sets ACT_H to the SHA-256 of %1 (empty when the file is missing).
set "ACT_H="
if not exist "%~1" exit /b 0
rem certutil prints three lines; only the bare hash line has no colon in it.
for /f "tokens=* delims=" %%L in ('certutil -hashfile "%~1" SHA256 ^| findstr /v ":"') do if not defined ACT_H set "ACT_H=%%L"
rem Older certutil builds separate the byte pairs with spaces.
set "ACT_H=!ACT_H: =!"
exit /b 0

:ActualSize
rem Sets ACT_S to the byte count of %1 (0 when the file is missing).
set "ACT_S=0"
if not exist "%~1" exit /b 0
for %%F in ("%~1") do set "ACT_S=%%~zF"
exit /b 0

rem ===========================================================================
:TryGit
rem Preferred path for a fresh tree: clone and detach at the pinned commit.
where git >nul 2>nul
if errorlevel 1 (
    echo [fetch-dict] warn: git not found in PATH, using direct download.
    exit /b 0
)
if exist "%DEST%\.git" goto :TryGitCheckout
if exist "%DEST%" rmdir /s /q "%DEST%"
echo [fetch-dict] cloning rime-ice ...
git clone "%REPO%" "%DEST%"
if errorlevel 1 goto :TryGitFailed
:TryGitCheckout
pushd "%DEST%"
git fetch --all --tags
git checkout --detach "%COMMIT%"
if errorlevel 1 goto :TryGitCheckoutFailed
popd
set "MODE=git"
exit /b 0
:TryGitCheckoutFailed
popd
:TryGitFailed
echo [fetch-dict] warn: git path failed, falling back to direct download.
if exist "%DEST%\.git" rmdir /s /q "%DEST%"
exit /b 0

rem ===========================================================================
:WriteProvenance
rem Keep the "pinned commit" claim falsifiable even without a .git directory.
rem Byte counts sit next to the hashes so a short file is visible at a glance.
(
    echo rime-ice provenance -- generated by scripts\fetch-dict.cmd
    echo repository: https://github.com/iDvel/rime-ice
    echo commit    : %COMMIT%
    echo method    : %MODE%
    echo files     : cn_dicts\base.dict.yaml cn_dicts\8105.dict.yaml cn_dicts\others.dict.yaml
    echo.
) > "%DEST%\PROVENANCE.txt"
for %%N in (base 8105 others) do call :ProvenanceOne %%N
exit /b 0

:ProvenanceOne
call :ResolveExpected %~1
set "NAME=%~1"
set "OUT=%DEST%\cn_dicts\%NAME%.dict.yaml"
call :ActualHash "%OUT%"
call :ActualSize "%OUT%"
>> "%DEST%\PROVENANCE.txt" echo cn_dicts\%NAME%.dict.yaml SHA256 !ACT_H!
>> "%DEST%\PROVENANCE.txt" echo cn_dicts\%NAME%.dict.yaml bytes  !ACT_S! (expected !EXP_S!)
exit /b 0
