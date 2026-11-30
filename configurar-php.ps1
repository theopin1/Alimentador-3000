# Cria o php.ini do PHP instalado pelo winget e ativa as extensoes do Laravel/MySQL
$ErrorActionPreference = 'Stop'
$pkg = Get-ChildItem "$env:LOCALAPPDATA\Microsoft\WinGet\Packages" -Directory -Filter 'PHP.PHP.8.4*' | Select-Object -First 1
if (-not $pkg) { Write-Host 'PHP do winget nao encontrado.' -ForegroundColor Red; exit 1 }
$dir = $pkg.FullName
$ini = Join-Path $dir 'php.ini'
if (-not (Test-Path $ini)) { Copy-Item (Join-Path $dir 'php.ini-development') $ini }

$c = Get-Content $ini -Raw
$c = $c -replace '(?m)^;\s*extension_dir\s*=\s*"ext"', 'extension_dir = "ext"'
foreach ($e in 'curl','fileinfo','mbstring','openssl','pdo_mysql','pdo_sqlite','sqlite3','zip') {
    $c = $c -replace "(?m)^;extension=$e\s*$", "extension=$e"
}
Set-Content $ini $c -Encoding ASCII

Write-Host "php.ini configurado em: $ini" -ForegroundColor Green
Write-Host 'Extensoes ativas:'
& (Join-Path $dir 'php.exe') -m | Select-String -Pattern '^(curl|fileinfo|mbstring|openssl|pdo_mysql)$'
