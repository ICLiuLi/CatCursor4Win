param([string]$Toolchain,[string]$BuildDirectory,[string]$Output)
$ErrorActionPreference='Stop'
$root=(Resolve-Path "$PSScriptRoot/../../../..").Path
if(!$Output){$Output="$root/dist/technical/E03/$([guid]::NewGuid().ToString('N'))"}
$out=(New-Item -ItemType Directory -Path $Output).FullName
. "$PSScriptRoot/../build-probe.ps1" -Toolchain $Toolchain -BuildDirectory $BuildDirectory -Out $out
New-TechnicalProbe "$PSScriptRoot/../T03/measure.cpp" bitmap-metrics @('-DCATCURSOR_CACHE_DIAGNOSTICS')
Invoke-TechnicalProbe bitmap-metrics counts.csv @('--bitmaps')
Write-Output $out
