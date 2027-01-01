# The production build runs the motion checks and the other release tests.
param([string]$Toolchain)
$ErrorActionPreference='Stop'
$root=(Resolve-Path "$PSScriptRoot/../../..").Path
& "$root/Windows/build.ps1" -Toolchain $Toolchain
