param([string]$Toolchain,[string]$BuildDirectory,[string]$Output)
$ErrorActionPreference='Stop'
$root=(Resolve-Path "$PSScriptRoot/../../../..").Path
if(!$Output){$Output="$root/dist/technical/E01/$([guid]::NewGuid().ToString('N'))"}
$out=(New-Item -ItemType Directory -Path $Output).FullName
. "$PSScriptRoot/../build-probe.ps1" -Toolchain $Toolchain -BuildDirectory $BuildDirectory -Out $out
$source="$root/Windows/prototypes/native-devon/full"
$packed="$BuildDirectory/motion"
New-TechnicalProbe "$PSScriptRoot/decode.cpp" motion-memory @('-municode')
Invoke-TechnicalProbe motion-memory decoding.csv @($source,$packed)
foreach($phase in 'fresh','switch'){
    foreach($method in 0..2){
        Invoke-TechnicalProbe motion-memory "isolated-$phase-$method.csv" @($source,$packed,[string]$method,$phase)
    }
}
Write-Output $out
