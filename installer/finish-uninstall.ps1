# SPDX-License-Identifier: GPL-3.0-only
# Copyright (C) 2026 NoAdIME contributors
#
# Finish a NoAdIME "delete everything" uninstall at the next boot. The TSF
# hosts can recreate data while Windows is shutting down, after PendingFile-
# RenameOperations has already captured the old directory contents.

$ErrorActionPreference = 'Stop'

$taskName = 'NoAdIME Cleanup'
$appKey = 'Software\NoAdIME'
$uninstallKey = 'Software\Microsoft\Windows\CurrentVersion\Uninstall\NoAdIME'
$cleanupDir = Join-Path $env:ProgramData 'NoAdIME\Cleanup'
$cleanupParent = Split-Path -Parent $cleanupDir
$logPath = Join-Path $cleanupDir 'last-cleanup.log'

function Write-CleanupLog([string] $message) {
    New-Item -ItemType Directory -Path $cleanupDir -Force | Out-Null
    Add-Content -LiteralPath $logPath -Value (
        '{0:O} {1}' -f (Get-Date), $message) -Encoding UTF8
}

function Test-SafeInstallPath([string] $path) {
    if ([string]::IsNullOrWhiteSpace($path) -or
        $path -notmatch '^[A-Za-z]:\\') {
        return $false
    }
    if ($path.Length -le 3 -or $path.Length -gt 200 -or
        $path -match '(^|\\)\.\.(\\|$)') {
        return $false
    }

    try {
        $fullPath = [IO.Path]::GetFullPath($path).TrimEnd('\')
    }
    catch {
        return $false
    }

    $programFilesX86 = [Environment]::GetEnvironmentVariable('ProgramFiles(x86)')
    $reserved = @(
        $env:SystemRoot,
        $env:ProgramFiles,
        $programFilesX86,
        $env:ProgramW6432,
        (Join-Path $env:SystemDrive 'ProgramData'),
        (Join-Path $env:SystemDrive 'Users')
    ) | Where-Object { -not [string]::IsNullOrWhiteSpace($_) }

    foreach ($root in $reserved) {
        $normalizedRoot = [IO.Path]::GetFullPath($root).TrimEnd('\')
        if ($fullPath.Equals($normalizedRoot, [StringComparison]::OrdinalIgnoreCase) -or
            $fullPath.StartsWith($normalizedRoot + '\',
                [StringComparison]::OrdinalIgnoreCase)) {
            return $false
        }
    }
    return $true
}

function Remove-AppRegistryState {
    foreach ($view in @(
        [Microsoft.Win32.RegistryView]::Registry32,
        [Microsoft.Win32.RegistryView]::Registry64)) {
        $base = [Microsoft.Win32.RegistryKey]::OpenBaseKey(
            [Microsoft.Win32.RegistryHive]::LocalMachine, $view)
        try {
            foreach ($keyName in @($appKey, $uninstallKey)) {
                try {
                    $base.DeleteSubKeyTree($keyName, $false)
                }
                catch [System.ArgumentException] {
                    # The key was already removed.
                }
            }
        }
        finally {
            $base.Dispose()
        }
    }
}

try {
    $base32 = [Microsoft.Win32.RegistryKey]::OpenBaseKey(
        [Microsoft.Win32.RegistryHive]::LocalMachine,
        [Microsoft.Win32.RegistryView]::Registry32)
    try {
        $appRegistry = $base32.OpenSubKey($appKey)
        $installDir = if ($null -ne $appRegistry) {
            [string] $appRegistry.GetValue('InstallDir', '')
        }
        else {
            ''
        }
        if ($null -ne $appRegistry) {
            $appRegistry.Dispose()
        }
    }
    finally {
        $base32.Dispose()
    }

    if (-not (Test-SafeInstallPath $installDir)) {
        throw "Unsafe or missing install path: '$installDir'"
    }

    $installDir = [IO.Path]::GetFullPath($installDir).TrimEnd('\')
    for ($attempt = 1; $attempt -le 30; $attempt++) {
        if (-not (Test-Path -LiteralPath $installDir)) {
            break
        }
        try {
            Remove-Item -LiteralPath $installDir -Recurse -Force -ErrorAction Stop
        }
        catch {
            if ($attempt -eq 30) {
                throw
            }
            Start-Sleep -Seconds 2
        }
    }
    if (Test-Path -LiteralPath $installDir) {
        throw "Install directory still exists: $installDir"
    }

    Remove-AppRegistryState

    Set-Location -LiteralPath $env:SystemDrive
    Remove-Item -LiteralPath $cleanupDir -Recurse -Force -ErrorAction Stop
    if (Test-Path -LiteralPath $cleanupDir) {
        throw "Cleanup state directory still exists: $cleanupDir"
    }
    if (Test-Path -LiteralPath $cleanupParent) {
        Remove-Item -LiteralPath $cleanupParent -Force -ErrorAction Stop
        if (Test-Path -LiteralPath $cleanupParent) {
            throw "Cleanup parent directory still exists: $cleanupParent"
        }
    }

    # Delete the scheduled task last. Task Scheduler may terminate this process
    # while deleting its own running instance; all filesystem and registry work
    # above is already complete at that point.
    $schtasks = Join-Path $env:SystemRoot 'System32\schtasks.exe'
    & $schtasks /Delete /TN $taskName /F 2>&1 | Out-Null
    if ($LASTEXITCODE -ne 0) {
        $taskLog = Join-Path $env:TEMP 'NoAdIME-cleanup-task-delete.log'
        Add-Content -LiteralPath $taskLog -Encoding UTF8 -Value (
            '{0:O} schtasks delete failed with exit code {1}' -f
            (Get-Date), $LASTEXITCODE)
        exit 1
    }
    exit 0
}
catch {
    try {
        Write-CleanupLog ("Cleanup failed: {0}" -f $_.Exception.Message)
    }
    catch {
        # There is no reliable logging location left. Keep the task for diagnosis.
    }
    exit 1
}
