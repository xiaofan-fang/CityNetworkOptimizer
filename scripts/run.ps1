#requires -Version 5.1
<#
.SYNOPSIS
  Start the built CityNetworkOptimizer local server.
.EXAMPLE
  .\scripts\run.ps1 -Port 8080
  .\scripts\run.ps1 -Background -Port 8080 -NoBrowser
#>
[CmdletBinding()]
param(
    [string]$Config = '',
    [int]$Port = 0,
    [switch]$NoBrowser,
    [switch]$Background
)
$ErrorActionPreference = 'Stop'
$root = (Resolve-Path (Join-Path $PSScriptRoot '..')).Path
$exe = Join-Path $root 'build\citywire_server.exe'
if (-not (Test-Path -LiteralPath $exe)) {
    throw '尚未构建 build\citywire_server.exe，请先运行 .\scripts\build.ps1。'
}
$serverArgs = @()
if ($Config) {
    if (-not [System.IO.Path]::IsPathRooted($Config)) { $Config = Join-Path $root $Config }
    if (-not (Test-Path -LiteralPath $Config)) { throw "找不到配置文件：$Config" }
    $serverArgs += @('--config', (Resolve-Path -LiteralPath $Config).Path)
}
if ($Port -gt 0) { $serverArgs += @('--port', [string]$Port) }
if ($NoBrowser) { $serverArgs += '--no-browser' }

if ($Background) {
    $p = Start-Process -FilePath $exe -ArgumentList $serverArgs -WorkingDirectory $root -PassThru -WindowStyle Hidden
    Write-Host ("已启动 citywire_server.exe，PID={0}。日志位于 build\ 下；停止可用 Stop-Process -Id {0}。" -f $p.Id)
    return
}
& $exe @serverArgs
exit $LASTEXITCODE
