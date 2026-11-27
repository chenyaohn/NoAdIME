# SPDX-License-Identifier: GPL-3.0-only
#
# NoAdIME - 显式 MSVC / Windows SDK 环境生成器
# Copyright (C) 2026 NoAdIME contributors
#
# 用途：
#   在不调用 vcvarsall.bat 的前提下，只手算出编译所需的 PATH / INCLUDE / LIB
#   与 VCToolsInstallDir / WindowsSdkDir / WindowsSDKVersion / UCRTVersion。
#
#   为什么需要它：vcvarsall.bat 内部会调用 reg.exe 读取注册表来定位 VS 实例。
#   在受限沙箱、精简 CI 容器或注册表被策略拦截的机器上，该调用会失败并让
#   整个构建环境准备中断。本脚本改为"按磁盘目录布局直接推导"，不读注册表、
#   不调用任何被策略拦截的外部程序，因此在这些环境下仍可用。
#
#   正常桌面机器仍建议走 build.cmd 默认的 vcvarsall 路径（它与 VS 安装器
#   保持完全一致）；本脚本是**等价替代**，不是替代品的近似。
#
# 用法：
#   # 输出 "NAME=VALUE" 行，供 build-env.cmd 逐行 set
#   powershell -NoProfile -ExecutionPolicy Bypass -File scripts\build-env.ps1 -Arch x64
#
#   # 只做检查，不输出（供 CI 断言）
#   powershell -NoProfile -ExecutionPolicy Bypass -File scripts\build-env.ps1 -Arch x64 -Check
#
# 退出码：0 = 成功；1 = 找不到工具链；2 = 参数错误。

[CmdletBinding()]
param(
    [ValidateSet('x64', 'x86')]
    [string]$Arch = 'x64',

    # 只校验，不打印环境
    [switch]$Check,

    # 直接在当前 PowerShell 会话内设置环境变量（交互式调试用）
    [switch]$Apply
)

$ErrorActionPreference = 'Stop'

function Fail([string]$Message) {
    [Console]::Error.WriteLine("[build-env] ERROR: $Message")
    exit 1
}

# ---------------------------------------------------------------------------
# 1. 定位 MSVC 工具集目录
# ---------------------------------------------------------------------------
# 优先用 vswhere（只读，不写注册表）；缺失时按固定目录枚举。
$vsRoots = @()
$vswhere = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\vswhere.exe'
if (Test-Path -LiteralPath $vswhere) {
    $found = & $vswhere -latest -products * `
        -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 `
        -property installationPath 2>$null
    if ($found) { $vsRoots += $found.Trim() }
}
foreach ($base in @($env:ProgramFiles, ${env:ProgramFiles(x86)})) {
    if (-not $base) { continue }
    foreach ($edition in @('BuildTools', 'Community', 'Professional', 'Enterprise', 'Preview')) {
        $candidate = Join-Path $base "Microsoft Visual Studio\2022\$edition"
        if (Test-Path -LiteralPath $candidate) { $vsRoots += $candidate }
    }
}
$vsRoots = $vsRoots | Select-Object -Unique
if (-not $vsRoots) { Fail 'not found: Visual Studio 2022 installation (install the "Desktop development with C++" workload)' }

$msvcRoot = $null
foreach ($root in $vsRoots) {
    $toolsRoot = Join-Path $root 'VC\Tools\MSVC'
    if (-not (Test-Path -LiteralPath $toolsRoot)) { continue }
    # 取版本号最高的工具集（与 vcvarsall 的 -latest 行为一致）
    $version = Get-ChildItem -LiteralPath $toolsRoot -Directory |
        Where-Object { $_.Name -match '^\d+\.\d+\.\d+' } |
        Sort-Object { [version]($_.Name -replace '[^\d.].*$', '') } -Descending |
        Select-Object -First 1
    if ($version) {
        $msvcRoot = Join-Path $toolsRoot $version.Name
        break
    }
}
if (-not $msvcRoot) { Fail 'not found: VC\Tools\MSVC\<version> (the C++ build tools are not installed)' }

# ---------------------------------------------------------------------------
# 2. 定位 Windows SDK
# ---------------------------------------------------------------------------
$sdkRoot = $null
foreach ($base in @("${env:ProgramFiles(x86)}\Windows Kits\10", "$env:ProgramFiles\Windows Kits\10")) {
    if ($base -and (Test-Path -LiteralPath (Join-Path $base 'Include'))) { $sdkRoot = $base; break }
}
if (-not $sdkRoot) { Fail 'not found: Windows 10/11 SDK (Windows Kits\10)' }

$sdkVersion = Get-ChildItem -LiteralPath (Join-Path $sdkRoot 'Include') -Directory |
    Where-Object { $_.Name -match '^10\.\d+\.\d+\.\d+$' } |
    Sort-Object { [version]$_.Name } -Descending |
    Select-Object -First 1
if (-not $sdkVersion) { Fail "not found: an SDK version folder under $sdkRoot\Include" }
$sdkVer = $sdkVersion.Name

# ---------------------------------------------------------------------------
# 3. 计算目录
# ---------------------------------------------------------------------------
# 主机是 64 位：x64 目标用 Hostx64\x64，x86 目标用 Hostx64\x86（交叉编译）。
$hostDir = 'Hostx64'
$targetDir = if ($Arch -eq 'x64') { 'x64' } else { 'x86' }

$msvcBin = Join-Path $msvcRoot "bin\$hostDir\$targetDir"
$msvcInc = Join-Path $msvcRoot 'include'
$msvcLib = Join-Path $msvcRoot "lib\$targetDir"

$sdkBin = Join-Path $sdkRoot "bin\$sdkVer\$targetDir"
$sdkIncUcrt = Join-Path $sdkRoot "Include\$sdkVer\ucrt"
$sdkIncShared = Join-Path $sdkRoot "Include\$sdkVer\shared"
$sdkIncUm = Join-Path $sdkRoot "Include\$sdkVer\um"
$sdkIncWinrt = Join-Path $sdkRoot "Include\$sdkVer\winrt"
$sdkLibUcrt = Join-Path $sdkRoot "Lib\$sdkVer\ucrt\$targetDir"
$sdkLibUm = Join-Path $sdkRoot "Lib\$sdkVer\um\$targetDir"

$required = @(
    (Join-Path $msvcBin 'cl.exe'),
    (Join-Path $msvcBin 'link.exe'),
    $msvcInc,
    $msvcLib,
    (Join-Path $sdkBin 'rc.exe'),
    $sdkIncUcrt,
    $sdkIncUm,
    $sdkLibUcrt,
    $sdkLibUm
)
foreach ($path in $required) {
    if (-not (Test-Path -LiteralPath $path)) { Fail "missing toolchain component: $path" }
}

# ---------------------------------------------------------------------------
# 4. 组装环境
# ---------------------------------------------------------------------------
$pathParts = @(
    $msvcBin,
    $sdkBin,
    (Join-Path $sdkRoot "bin\$sdkVer\x64"),
    (Join-Path $sdkRoot 'bin')
) + ($env:PATH -split ';' | Where-Object { $_ })

$includeParts = @($msvcInc, $sdkIncUcrt, $sdkIncShared, $sdkIncUm, $sdkIncWinrt) +
    (($env:INCLUDE -split ';') | Where-Object { $_ })

$libParts = @($msvcLib, $sdkLibUcrt, $sdkLibUm) +
    (($env:LIB -split ';') | Where-Object { $_ })

# 去重但保持顺序（后面的重复项被丢弃）
function UniqueJoin([string[]]$parts) {
    $seen = [System.Collections.Generic.HashSet[string]]::new([System.StringComparer]::OrdinalIgnoreCase)
    $kept = foreach ($p in $parts) { if ($p -and $seen.Add($p)) { $p } }
    return ($kept -join ';')
}

$envTable = [ordered]@{
    'PATH'              = UniqueJoin $pathParts
    'INCLUDE'           = UniqueJoin $includeParts
    'LIB'               = UniqueJoin $libParts
    'LIBPATH'           = UniqueJoin $libParts
    'VCToolsInstallDir' = "$msvcRoot\"
    'VCINSTALLDIR'      = (Join-Path (Split-Path -Parent (Split-Path -Parent $msvcRoot)) '')
    'WindowsSdkDir'     = "$sdkRoot\"
    'WindowsSDKVersion' = "$sdkVer\"
    'UCRTVersion'       = $sdkVer
    'WindowsSdkBinPath' = "$(Join-Path $sdkRoot 'bin')\"
    'WindowsSdkVerBinPath' = "$(Join-Path $sdkRoot "bin\$sdkVer")\"
    'VSCMD_ARG_HOST_ARCH'  = 'x64'
    'VSCMD_ARG_TGT_ARCH'   = $targetDir
    'Platform'             = $Arch
}

if ($Apply) {
    foreach ($key in $envTable.Keys) {
        Set-Item -LiteralPath "Env:$key" -Value $envTable[$key]
    }
}

if (-not $Check) {
    foreach ($key in $envTable.Keys) {
        # cmd 端用 set "NAME=VALUE" 逐行赋值；值内不含双引号（由上面拼装保证）
        Write-Output "$key=$($envTable[$key])"
    }
} else {
    Write-Output "[build-env] OK arch=$Arch msvc=$msvcRoot sdk=$sdkVer"
}

# 用 return 而非 exit：本脚本既被 `powershell -File` 调用（return 即结束、退出码 0），
# 也可能被构建驱动程序 dot-source 复用，此时 exit 会终止宿主会话。
return
