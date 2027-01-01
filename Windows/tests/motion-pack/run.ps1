# Confirm the five-cat build still matches the reviewed animation renders.
param([string]$Toolchain)
$ErrorActionPreference='Stop'
$root=(Resolve-Path "$PSScriptRoot/../../..").Path
& "$root/Windows/build.ps1" -Toolchain $Toolchain -Test -CompatibilityAsset
$expected='1B021E77D0C0FBE2B73A017E2EC601D271E862B494598070D98042730858282E'
$actual=Get-FileHash "$root/dist/native-realtime-full/cpu-pixels.txt"
if($actual.Hash -ne $expected){throw 'Rendered pixels differ from the reviewed animation baseline'}
Write-Output "Pixel records match $($actual.Hash)"
& "$PSScriptRoot/load.ps1" -Toolchain $Toolchain
