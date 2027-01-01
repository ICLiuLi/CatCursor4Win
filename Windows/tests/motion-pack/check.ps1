# Verify the poses and pixels of the production build.
param([string]$Toolchain)
$ErrorActionPreference='Stop'
$root=(Resolve-Path "$PSScriptRoot/../../..").Path
$expected='20E2BEAF34B9DCDC08D37CC3202DC509613F1DDC09023A94B5FAFAB5AF3085B8'
$actual=Get-FileHash "$root/dist/native-realtime-full/cpu-pixels.txt"
if($actual.Hash -ne $expected){throw "Rendered pixels differ from the reviewed animation baseline: $($actual.Hash)"}
Write-Output "Pixel records match $($actual.Hash)"
& "$PSScriptRoot/load.ps1" -Toolchain $Toolchain
