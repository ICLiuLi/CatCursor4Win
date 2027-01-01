param([string]$Toolchain,[string]$BuildDirectory,[string]$Output,[switch]$SwitchOnly)
$ErrorActionPreference='Stop'
$root=(Resolve-Path "$PSScriptRoot/../../../..").Path
if(!$Output){$Output="$root/dist/technical/T03/$([guid]::NewGuid().ToString('N'))"}
$out=(New-Item -ItemType Directory -Path $Output).FullName
. "$PSScriptRoot/../build-probe.ps1" -Toolchain $Toolchain -BuildDirectory $BuildDirectory -Out $out
New-TechnicalProbe "$PSScriptRoot/measure.cpp" cache-metrics @('-DCATCURSOR_CACHE_DIAGNOSTICS')
$arguments=@()
if($SwitchOnly){$arguments+= '--modes'}
Invoke-TechnicalProbe cache-metrics counts.csv $arguments
Write-Output $out
