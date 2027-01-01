# Confirm the five-cat P0 build still matches the released v1.5.0 pixels.
param([string]$Toolchain)
$ErrorActionPreference='Stop'
$root=(Resolve-Path "$PSScriptRoot/../../..").Path
& "$root/Windows/build.ps1" -Toolchain $Toolchain -Test -CompatibilityAsset
$expected=Get-Content "$root/Windows/tests/results/v1.5.0/summary.json" -Raw | ConvertFrom-Json
$actual=Get-FileHash "$root/dist/native-realtime-full/cpu-pixels.txt"
if($actual.Hash -ne $expected.pixelRecordSha256){throw 'Rendered pixels differ from v1.5.0'}
Write-Output "Pixel records match $($actual.Hash)"
& "$PSScriptRoot/load.ps1" -Toolchain $Toolchain
