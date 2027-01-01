param([string]$Toolchain,[string]$Output)
$ErrorActionPreference='Stop'
$root=(Resolve-Path "$PSScriptRoot/../../../..").Path
if(!$Output){$Output="$root/dist/technical/T02/$([guid]::NewGuid().ToString('N'))"}
$out=(New-Item -ItemType Directory -Path $Output).FullName
. "$PSScriptRoot/../build-probe.ps1" -Toolchain $Toolchain -Out $out
New-TechnicalProbe "$PSScriptRoot/recovery.cpp" recovery -Standalone
Invoke-TechnicalProbe recovery recovery.csv
Write-Output "$out/recovery.csv"
