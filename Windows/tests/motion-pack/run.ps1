# Confirm the five-cat build still matches the reviewed animation renders.
param([string]$Toolchain)
$ErrorActionPreference='Stop'
$root=(Resolve-Path "$PSScriptRoot/../../..").Path
& "$root/Windows/build.ps1" -Toolchain $Toolchain -Test -CompatibilityAsset
$expected='6D2C29FD4759AD2ED05001248B2BA70837C080B44748370A457AD81BAFF89275'
$actual=Get-FileHash "$root/dist/native-realtime-full/cpu-pixels.txt"
if($actual.Hash -ne $expected){throw 'Rendered pixels differ from the reviewed animation baseline'}
Write-Output "Pixel records match $($actual.Hash)"
& "$PSScriptRoot/load.ps1" -Toolchain $Toolchain
