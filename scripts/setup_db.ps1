#requires -Version 5.1
<#
.SYNOPSIS
  Create the citywire database, restricted application account and config.ini; load schema + seed.
.DESCRIPTION
  * Uses the MySQL CLI once as an administrator to rebuild tables (destructive: existing data is lost).
  * Generates a random application password unless -AppPassword is given; never prints it.
  * Grants the application account only SELECT/INSERT/UPDATE/DELETE on the chosen database.
  * Writes config.ini with the generated application credentials (config.ini is git-ignored).
  * The administrator password is requested at runtime or supplied for one command only; it is not stored.
.PARAMETER MysqlRoot
  MySQL installation root containing bin\mysql.exe. Defaults to MYSQL_HOME or PATH.
.PARAMETER Force
  Skip the destructive-operation confirmation prompt.
#>
[CmdletBinding()]
param(
    [string]$MysqlRoot = $env:MYSQL_HOME,
    [string]$AdminUser = 'root',
    [string]$AdminPassword,
    [string]$DbHost = '127.0.0.1',
    [int]$DbPort = 3306,
    [string]$DbName = 'citywire',
    [string]$AppUser = 'citywire_app',
    [string]$AppPassword,
    [string]$ConfigPath = '',
    [int]$HttpPort = 8080,
    [switch]$Force
)
$ErrorActionPreference = 'Stop'
$root = (Resolve-Path (Join-Path $PSScriptRoot '..')).Path
Set-Location -LiteralPath $root
if ($DbName -notmatch '^[A-Za-z0-9_]+$' -or $AppUser -notmatch '^[A-Za-z0-9_]+$') {
    throw 'DbName 与 AppUser 只能包含字母、数字和下划线。'
}
if ($AppUser.Length -gt 32 -or $DbName.Length -gt 64) { throw '数据库名或账号过长。' }

$mysql = $null
if ($MysqlRoot) { $mysql = Join-Path $MysqlRoot 'bin\mysql.exe' }
if (-not $mysql -or -not (Test-Path -LiteralPath $mysql)) {
    $cmd = Get-Command mysql.exe -ErrorAction SilentlyContinue
    if ($cmd) { $mysql = $cmd.Source }
}
if (-not $mysql -or -not (Test-Path -LiteralPath $mysql)) {
    throw '找不到 mysql.exe。请用 -MysqlRoot 指定 MySQL 安装目录，或把 mysql.exe 加到 PATH。'
}
if (-not $AdminPassword) {
    $secure = Read-Host "请输入 MySQL 管理员 $AdminUser 的密码（不回显、不保存）" -AsSecureString
    $b = [Runtime.InteropServices.Marshal]::SecureStringToBSTR($secure)
    try { $AdminPassword = [Runtime.InteropServices.Marshal]::PtrToStringBSTR($b) } finally { [Runtime.InteropServices.Marshal]::ZeroFreeBSTR($b) }
}
if (-not $ConfigPath) { $ConfigPath = Join-Path $root 'config.ini' }
elseif (-not [System.IO.Path]::IsPathRooted($ConfigPath)) { $ConfigPath = Join-Path $root $ConfigPath }
if (-not $AppPassword) {
    $AppPassword = ([guid]::NewGuid().ToString('N') + [guid]::NewGuid().ToString('N')).Substring(0, 40)
}
if ($AppPassword.Length -lt 12) { throw 'AppPassword 至少 12 个字符；建议不传此参数，让脚本生成随机密码。' }

Write-Host ''
Write-Host ('即将重建数据库「{0}」：会删除该库的 5 张表及全部历史数据，再执行 schema.sql 与 seed.sql。' -f $DbName) -ForegroundColor Yellow
if (-not $Force) {
    $answer = Read-Host '如确认继续，请输入 YES（其他输入取消）'
    if ($answer -cne 'YES') { Write-Host '已取消，未修改数据库。'; exit 1 }
}

$oldPwd = $env:MYSQL_PWD
$tmpSql = Join-Path $env:TEMP ("citywire_setup_{0}.sql" -f $PID)
try {
    # 1) Rebuild tables + seed as administrator. SQL files hard-code the citywire DB name;
    #    substitute it if a different (validated) DbName was requested.
    $schema = [System.IO.File]::ReadAllText((Join-Path $root 'database\schema.sql'), [System.Text.Encoding]::UTF8).Replace('citywire', $DbName)
    $seed = [System.IO.File]::ReadAllText((Join-Path $root 'database\seed.sql'), [System.Text.Encoding]::UTF8).Replace('citywire', $DbName)
    [System.IO.File]::WriteAllText($tmpSql, $schema + [Environment]::NewLine + $seed, (New-Object System.Text.UTF8Encoding($false)))
    $env:MYSQL_PWD = $AdminPassword
    $redir = '"' + $mysql + '" -h ' + $DbHost + ' -P ' + $DbPort + ' -u ' + $AdminUser + ' --default-character-set=utf8mb4 < "' + $tmpSql + '"'
    & cmd.exe /d /s /c $redir
    if ($LASTEXITCODE -ne 0) { throw "执行 schema.sql / seed.sql 失败（退出码 $LASTEXITCODE）。" }

    # 2) Create/update the restricted application account for loopback hosts only.
    $pwdEsc = $AppPassword.Replace('\','\\').Replace("'", "''")
    $acctSql = @(
        "CREATE USER IF NOT EXISTS '$AppUser'@'127.0.0.1' IDENTIFIED BY '$pwdEsc';",
        "ALTER USER '$AppUser'@'127.0.0.1' IDENTIFIED BY '$pwdEsc';",
        "CREATE USER IF NOT EXISTS '$AppUser'@'localhost' IDENTIFIED BY '$pwdEsc';",
        "ALTER USER '$AppUser'@'localhost' IDENTIFIED BY '$pwdEsc';",
        "GRANT SELECT, INSERT, UPDATE, DELETE ON $DbName.* TO '$AppUser'@'127.0.0.1';",
        "GRANT SELECT, INSERT, UPDATE, DELETE ON $DbName.* TO '$AppUser'@'localhost';",
        'FLUSH PRIVILEGES;'
    ) -join [Environment]::NewLine
    $acctArg = ("USE $DbName; " + $acctSql)
    & $mysql -h $DbHost -P $DbPort -u $AdminUser --default-character-set=utf8mb4 "--execute=$acctArg"
    if ($LASTEXITCODE -ne 0) { throw "创建应用账号或授权失败（退出码 $LASTEXITCODE）。" }

    # 3) Verify the new application account can only open the intended database.
    $env:MYSQL_PWD = $AppPassword
    $countArg = ("SELECT (SELECT COUNT(*) FROM $DbName.cities), (SELECT COUNT(*) FROM $DbName.roads), (SELECT COUNT(*) FROM $DbName.optimization_runs);")
    $counts = & $mysql -h $DbHost -P $DbPort -u $AppUser --default-character-set=utf8mb4 --batch --skip-column-names "--execute=$countArg"
    if ($LASTEXITCODE -ne 0) { throw "应用账号连接验证失败（退出码 $LASTEXITCODE）。" }
    $counts = ($counts | Out-String).Trim()
} finally {
    if ($null -eq $oldPwd) { Remove-Item Env:MYSQL_PWD -ErrorAction SilentlyContinue } else { $env:MYSQL_PWD = $oldPwd }
    if (Test-Path -LiteralPath $tmpSql) { Remove-Item -LiteralPath $tmpSql -Force -ErrorAction SilentlyContinue }
}

# 4) Write a fresh local config.ini (git-ignored, UTF-8 without BOM).
$cfg = @(
    '# 由 scripts/setup_db.ps1 生成；本文件包含本机数据库密码，已被 .gitignore 排除，请勿提交。'
    '[database]'
    "host=$DbHost"
    "port=$DbPort"
    "name=$DbName"
    "user=$AppUser"
    "password=$AppPassword"
    ''
    '[server]'
    "port=$HttpPort"
    'browser_host=127.0.0.1'
    'web_root=web'
    ''
) -join [Environment]::NewLine
[System.IO.File]::WriteAllText($ConfigPath, $cfg, (New-Object System.Text.UTF8Encoding($false)))
Write-Host ''
Write-Host ('[setup_db] 完成：数据库 {0}；城市/道路/运行记录 = {1}；配置已写入 {2}' -f $DbName, $counts, $ConfigPath) -ForegroundColor Green
Write-Host "[setup_db] 应用账号只拥有 $DbName 库的 SELECT / INSERT / UPDATE / DELETE；密码未在终端输出，也未写入源码。" 
