# Verify the poses and pixels of the production build.
param([string]$Toolchain)
$ErrorActionPreference='Stop'
$root=(Resolve-Path "$PSScriptRoot/../../..").Path
$expected='62915FCF76252814FFC144B4AC31F0914A8FB6CC537CC7CCF8FC9E1097018CF3'
$actual=Get-FileHash "$root/dist/native-realtime-full/cpu-pixels.txt"
if($actual.Hash -ne $expected){throw "Rendered pixels differ from the reviewed animation baseline: $($actual.Hash)"}
Write-Output "Pixel records match $($actual.Hash)"
& "$PSScriptRoot/load.ps1" -Toolchain $Toolchain
