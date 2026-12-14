# Builds the Windows downloads from an existing Release build:
#   dist\FUP-Installer-Windows.exe  (all 8 plugins)   dist\FUP-<Name>-Windows.exe (one each)
# Usage (PowerShell):  .\packaging\windows\package.ps1 [-Build build]
param([string]$Build = "build")
$ErrorActionPreference = "Stop"
Set-Location (Join-Path $PSScriptRoot "..\..")
$names = @("Snap","Sculpt","Statik","Coro","Swell","Chop","Pulse","Spacio")
$iscc = @("${env:ProgramFiles(x86)}\Inno Setup 6\ISCC.exe", "$env:ProgramFiles\Inno Setup 6\ISCC.exe") | Where-Object { Test-Path $_ } | Select-Object -First 1
if (-not $iscc) { throw "Inno Setup 6 not found (choco install innosetup)" }
$app = Get-ChildItem -Recurse -Path $Build -Filter "FUP Installer.exe" | Where-Object { $_.FullName -like "*FupInstaller_artefacts*" } | Select-Object -First 1
if (-not $app) { throw "FUP Installer.exe not found in $Build" }
New-Item -ItemType Directory -Force -Path dist | Out-Null

function Make-Variant([string]$out, [string[]]$plugins) {
    $stage = Join-Path (Get-Location) "build-stage\$out"
    if (Test-Path $stage) { Remove-Item -Recurse -Force $stage }
    New-Item -ItemType Directory -Force -Path "$stage\Payload\VST3", "$stage\Payload\Apps" | Out-Null
    Copy-Item $app.FullName "$stage\FUP Installer.exe"
    foreach ($n in $plugins) {
        $vst3 = Get-ChildItem -Recurse -Directory -Path "$Build\Fup${n}_artefacts" -Filter "FUP $n.vst3" | Select-Object -First 1
        $exe  = Get-ChildItem -Recurse -File -Path "$Build\Fup${n}_artefacts\Release\Standalone" -Filter "FUP $n.exe" | Select-Object -First 1
        Copy-Item -Recurse $vst3.FullName "$stage\Payload\VST3\FUP $n.vst3"
        Copy-Item $exe.FullName "$stage\Payload\Apps\FUP $n.exe"
    }
    & $iscc "/DStage=$stage" "/DOutName=$out" "packaging\windows\launcher.iss" | Out-Host
    if ($LASTEXITCODE -ne 0) { throw "ISCC failed for $out" }
    Write-Host "  -> dist\$out.exe"
}

Make-Variant "FUP-Installer-Windows" $names
foreach ($n in $names) { Make-Variant "FUP-$n-Windows" @($n) }
