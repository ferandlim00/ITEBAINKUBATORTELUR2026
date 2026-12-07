<#
.SYNOPSIS
  Compile & Upload cepat untuk Smart Hatchery ESP32 (Modular) menggunakan arduino-cli.
  Menggunakan build cache permanen agar core ESP32 & library tidak dikompilasi ulang.

.EXAMPLE
  .\fast_build.ps1                     # Compile saja (cek error tanpa upload)
  .\fast_build.ps1 -Port COM3          # Compile + Upload ke COM3 di 921600 baud
  .\fast_build.ps1 -Port COM3 -Baud 460800
#>

param(
  [string]$Port = "",
  [int]$Baud = 921600,
  [string]$Fqbn = "esp32:esp32:esp32doit-devkit-v1",
  [switch]$Clean
)

$ErrorActionPreference = "Stop"

$cliCmd = Get-Command arduino-cli -ErrorAction SilentlyContinue
$ideCli = "C:\Program Files\Arduino IDE\resources\app\lib\backend\resources\arduino-cli.exe"
$cliExe = if ($cliCmd) {
  $cliCmd.Source
} elseif (Test-Path "C:\Program Files\Arduino CLI\arduino-cli.exe") {
  "C:\Program Files\Arduino CLI\arduino-cli.exe"
} elseif (Test-Path $ideCli) {
  $ideCli
} else {
  $null
}

if (-not $cliExe) {
  Write-Host "[ERROR] arduino-cli belum terinstal." -ForegroundColor Red
  Write-Host "Instal via winget:  winget install ArduinoSA.CLI" -ForegroundColor Yellow
  Write-Host "Lalu jalankan:" -ForegroundColor Yellow
  Write-Host "  arduino-cli config init"
  Write-Host "  arduino-cli config add board_manager.additional_urls https://espressif.github.io/arduino-esp32/package_esp32_index.json"
  Write-Host "  arduino-cli core update-index && arduino-cli core install esp32:esp32"
  exit 1
}

$SketchDir = $PSScriptRoot
$CacheDir  = Join-Path $env:LOCALAPPDATA "arduino_cache_hatchery"

if ($Clean -and (Test-Path $CacheDir)) {
  Write-Host "[CLEAN] Menghapus build cache: $CacheDir" -ForegroundColor Yellow
  Remove-Item -Recurse -Force $CacheDir
}

if (-not (Test-Path $CacheDir)) {
  New-Item -ItemType Directory -Path $CacheDir | Out-Null
}

$sw = [System.Diagnostics.Stopwatch]::StartNew()
Write-Host "[BUILD] Mengompilasi paralel (--jobs 0) $SketchDir ..." -ForegroundColor Cyan
Write-Host "        Cache: $CacheDir" -ForegroundColor DarkGray

$fullFqbn = "${Fqbn}:UploadSpeed=$Baud,FlashFreq=80,DebugLevel=none,EraseFlash=none"
& $cliExe compile --jobs 0 --fqbn $fullFqbn --build-path $CacheDir $SketchDir

Write-Host "[BUILD] Selesai dalam $([math]::Round($sw.Elapsed.TotalSeconds, 1)) detik." -ForegroundColor Green

if ($Port -ne "") {
  $swUpload = [System.Diagnostics.Stopwatch]::StartNew()
  Write-Host "[UPLOAD] Mengunggah ke $Port ($Baud baud)..." -ForegroundColor Cyan
  & $cliExe upload -p $Port --fqbn $fullFqbn --input-dir $CacheDir $SketchDir
  Write-Host "[UPLOAD] Selesai dalam $([math]::Round($swUpload.Elapsed.TotalSeconds, 1)) detik." -ForegroundColor Green
}
