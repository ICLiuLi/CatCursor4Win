param([string]$Toolchain,[string]$BuildDirectory,[string]$Output)
$ErrorActionPreference='Stop'
$root=(Resolve-Path "$PSScriptRoot/../../../..").Path
if(!$Output){$Output="$root/dist/technical/E02/$([guid]::NewGuid().ToString('N'))"}
$out=(New-Item -ItemType Directory -Path $Output).FullName
. "$PSScriptRoot/../build-probe.ps1" -Toolchain $Toolchain -BuildDirectory $BuildDirectory -Out $out
New-TechnicalProbe "$PSScriptRoot/versions.cpp" versions
Invoke-TechnicalProbe versions versions.csv
Write-Output $out
