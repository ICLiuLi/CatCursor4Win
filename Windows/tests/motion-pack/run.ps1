# Confirm the five-cat build still matches the reviewed animation renders.
param([string]$Toolchain)
$ErrorActionPreference='Stop'
$root=(Resolve-Path "$PSScriptRoot/../../..").Path
& "$root/Windows/build.ps1" -Toolchain $Toolchain -Test -CompatibilityAsset
$expected='B36B7A4208E37FB6A5FC821D0F5B1FDB6BAE53FC4D92659DAB8BDF7CC39D77C7'
$actual=Get-FileHash "$root/dist/native-realtime-full/cpu-pixels.txt"
if($actual.Hash -ne $expected){throw 'Rendered pixels differ from the reviewed animation baseline'}
Write-Output "Pixel records match $($actual.Hash)"
& "$PSScriptRoot/load.ps1" -Toolchain $Toolchain
