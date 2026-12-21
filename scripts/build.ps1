#requires -Version 5.1
<#
.SYNOPSIS
  Configure and build CityNetworkOptimizer using Visual Studio's CMake + Ninja.
.DESCRIPTION
  Locates Visual Studio via vswhere, loads vcvars64.bat, then runs CMake and the build.
  No password is stored or read by this script.
.EXAMPLE
  .\scripts\build.ps1 -MysqlRoot "C:\Program Files\MySQL\MySQL Server 8.0"
#>
[CmdletBinding()]
param(
    [string]$MysqlRoot = $env:MYSQL_HOME,
    [string]$BuildDir = 'build',
    [ValidateSet('Debug','Release','RelWithDebInfo','MinSizeRel')]
    [string]$Config = 'Release',
    [switch]$Clean
)
$ErrorActionPreference = 'Stop'
$root = (Resolve-Path (Join-Path $PSScriptRoot '..')).Path
Set-Location -LiteralPath $root

if (-not $MysqlRoot) {
    $candidates = @(
        'C:\Program Files\MySQL\MySQL Server 8.0',
        'C:\Program Files\MySQL\MySQL Server 8.4',
        'C:\Program Files\MySQL\MySQL Server 9.0',
        'D:\MySQL Server 8.0'
    )
    foreach ($cand in $candidates) {
        if (Test-Path -LiteralPath (Join-Path $cand 'include\mysql.h')) { $MysqlRoot = $cand; break }
    }
}
if (-not $MysqlRoot -or -not (Test-Path -LiteralPath (Join-Path $MysqlRoot 'include\mysql.h'))) {
    throw '找不到 MySQL Connector/C。请用 -MysqlRoot 指定含 include\mysql.h 与 lib\libmysql.lib 的 MySQL 安装目录，或设置 MYSQL_HOME。'
}
$MysqlRoot = (Resolve-Path -LiteralPath $MysqlRoot).Path

$vswhere = Join-Path ([Environment]::GetEnvironmentVariable('ProgramFiles(x86)')) 'Microsoft Visual Studio\Installer\vswhere.exe'
if (-not (Test-Path -LiteralPath $vswhere)) { throw '找不到 vswhere.exe，请先安装 Visual Studio（含 C++ 生成工具）。' }
$vsPath = (& $vswhere -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath | Select-Object -First 1)
if (-not $vsPath) { throw 'vswhere 未找到带 MSVC x64 工具的 Visual Studio。' }
$vcvars = Join-Path $vsPath 'VC\Auxiliary\Build\vcvars64.bat'
$vsCmake = Join-Path $vsPath 'Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe'
$ninja = Join-Path $vsPath 'Common7\IDE\CommonExtensions\Microsoft\CMake\Ninja\ninja.exe'
if (-not (Test-Path -LiteralPath $vcvars)) { throw "找不到 vcvars64.bat：$vcvars" }
if (-not (Test-Path -LiteralPath $vsCmake)) { $vsCmake = 'cmake' }
if (-not (Test-Path -LiteralPath $ninja)) { $ninja = 'ninja' }

$buildAbs = $BuildDir
if (-not [System.IO.Path]::IsPathRooted($buildAbs)) { $buildAbs = Join-Path $root $buildAbs }
$buildAbs = [System.IO.Path]::GetFullPath($buildAbs)
$rootPrefix = $root.TrimEnd('\') + '\'
if (-not ($buildAbs + '\').StartsWith($rootPrefix, [System.StringComparison]::OrdinalIgnoreCase)) {
    throw "拒绝清理/写入项目目录之外的路径：$buildAbs"
}
$buildRel = $buildAbs.Substring($rootPrefix.Length)
if ($Clean -and (Test-Path -LiteralPath $buildAbs)) {
    Write-Host "[build] removing $buildAbs"
    Remove-Item -LiteralPath $buildAbs -Recurse -Force
}

# A temporary cmd file is used so vcvars64 can be loaded for cmake.exe/cl.exe.
# Windows PowerShell writes it in the current ANSI code page, which handles the
# Chinese workspace path in cmd.exe. Delete it even if the build fails.
$tmpCmd = Join-Path $env:TEMP ("citywire_build_{0}.cmd" -f $PID)
$lines = @(
    '@echo off',
    ('call "{0}" >nul' -f $vcvars),
    'if errorlevel 1 exit /b 1',
    ('"{0}" -S "." -B "{1}" -G Ninja -DCMAKE_BUILD_TYPE={2} -DMYSQL_ROOT="{3}" -DCMAKE_MAKE_PROGRAM="{4}"' -f $vsCmake, $buildRel, $Config, $MysqlRoot, $ninja),
    'if errorlevel 1 exit /b 1',
    ('"{0}" --build "{1}" --config {2}' -f $vsCmake, $buildRel, $Config),
    'exit /b %errorlevel%'
)
try {
    $ansi = [System.Text.Encoding]::GetEncoding([System.Globalization.CultureInfo]::CurrentCulture.TextInfo.ANSICodePage)
    [System.IO.File]::WriteAllText($tmpCmd, ($lines -join [Environment]::NewLine) + [Environment]::NewLine, [System.Text.Encoding]::ASCII)
    & cmd.exe /d /s /c ('"' + $tmpCmd + '"')
    $code = $LASTEXITCODE
} finally {
    if (Test-Path -LiteralPath $tmpCmd) { Remove-Item -LiteralPath $tmpCmd -Force -ErrorAction SilentlyContinue }
}
if ($code -ne 0) { throw "构建失败（退出码 $code）。请检查上方 CMake/MSVC 输出。" }
Write-Host "[build] OK: $(Join-Path $buildAbs 'citywire_server.exe')"
Write-Host "[build] 下一步：.\scripts\run.ps1 -Port 8080"
