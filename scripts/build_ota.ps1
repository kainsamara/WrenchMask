# Сборка OTA-бинарника WrenchMask: pio run + копирование firmware.bin в dist/.
# Запуск из корня репозитория: powershell -File scripts/build_ota.ps1
# Итог: dist/WrenchMask_<версия>_<yyyyMMdd-HHmmss>.bin (артефакт, dist/ в .gitignore).
# Внешних зависимостей нет: только PlatformIO этого же проекта.

$ErrorActionPreference = 'Stop'

# Корень проекта - родительская папка скрипта (pio нужен platformio.ini)
$root = Split-Path -Parent $PSScriptRoot
Set-Location $root

# pio.exe: установка PlatformIO в профиле пользователя (не зависит от имени
# пользователя и диска), фолбэк - pio из PATH
$pio = Join-Path $env:USERPROFILE '.platformio\penv\Scripts\pio.exe'
if (-not (Test-Path -LiteralPath $pio)) {
    $cmd = Get-Command pio -ErrorAction SilentlyContinue
    if (-not $cmd) {
        Write-Error 'pio.exe не найден ни в профиле PlatformIO, ни в PATH'
        exit 1
    }
    $pio = $cmd.Source
}

Write-Host "Сборка: $pio run"
& $pio run
if ($LASTEXITCODE -ne 0) {
    Write-Error "pio run завершился с кодом $LASTEXITCODE"
    exit $LASTEXITCODE
}

# Версия прошивки из include/config.h: #define FW_VERSION "x.y.z"
$configPath = Join-Path $root 'include\config.h'
$config = Get-Content -LiteralPath $configPath -Raw
if ($config -notmatch '(?m)^\s*#define\s+FW_VERSION\s+"([^"]+)"') {
    Write-Error "FW_VERSION не найден в $configPath"
    exit 1
}
$version = $Matches[1]

# Собранный бинарник
$src = Join-Path $root '.pio\build\esp32c3\firmware.bin'
if (-not (Test-Path -LiteralPath $src)) {
    Write-Error "Собранный firmware.bin не найден: $src"
    exit 1
}

# Размер против OTA-партиции app0/app1 из default.csv (0x140000 = 1310720 байт):
# бинарник больше партиции не зальется через /update, в dist он не попадает вовсе
$otaPartitionSize = 1310720
$size = (Get-Item -LiteralPath $src).Length
if ($size -gt $otaPartitionSize) {
    Write-Error ("Бинарник {0} байт больше OTA-партиции {1} байт - обновление не влезет" -f $size, $otaPartitionSize)
    exit 1
}

# Копирование собранного бинарника с версией и меткой времени в имени.
# Метка с секундами: подряд идущие сборки не затирают друг друга.
$dist = Join-Path $root 'dist'
New-Item -ItemType Directory -Force -Path $dist | Out-Null
$dst = Join-Path $dist ('WrenchMask_{0}_{1}.bin' -f $version, (Get-Date -Format 'yyyyMMdd-HHmmss'))
Copy-Item -LiteralPath $src -Destination $dst -Force

Write-Host ('OTA-бинарник: {0}' -f $dst)
Write-Host ('Размер: {0} байт ({1:N0} КБ)' -f $size, ($size / 1KB))
