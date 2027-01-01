param([string]$Toolchain,[string]$BuildDirectory,[string]$Output,[switch]$Power,[switch]$StartupOnly)
$ErrorActionPreference='Stop'
$root=(Resolve-Path "$PSScriptRoot/../../../..").Path
if(!$Output){$Output="$root/dist/technical/E04/$([guid]::NewGuid().ToString('N'))"}
$out=(New-Item -ItemType Directory -Path $Output).FullName
. "$PSScriptRoot/../build-probe.ps1" -Toolchain $Toolchain -BuildDirectory $BuildDirectory -Out $out
$Toolchain=Split-Path $toolBin -Parent
Get-CimInstance Win32_VideoController |
    Select-Object Name,CurrentRefreshRate,CurrentHorizontalResolution,CurrentVerticalResolution |
    Export-Csv "$out/display.csv" -Encoding utf8NoBOM
New-TechnicalProbe "$PSScriptRoot/startup.cpp" startup
$startup=@('round,initMs,firstSubmitMs,launchToFirstSubmitMs,privateInitBytes,privateSubmitBytes,peakPagefileBytes')
foreach($round in 1..12){
    $launched=[Diagnostics.Stopwatch]::GetTimestamp()
    $row=& "$out/startup.exe" $launched
    if($LASTEXITCODE){throw "Startup probe failed in round $round"}
    $startup+="${round},$row"
}
$startup | Set-Content -LiteralPath "$out/startup.csv" -Encoding utf8NoBOM
if($StartupOnly){Write-Output $out;return}
New-TechnicalProbe "$root/Windows/tests/measure-desktop.cpp" desktop @('-ldwmapi','-ld3d11','-ldxgi')
Invoke-TechnicalProbe desktop desktop.csv @('frames.csv','--modes')
if($Power){
    & "$root/Windows/prototypes/native-devon/full/measure-power.ps1" -Toolchain $Toolchain -Directory $out -Executable "$BuildDirectory/Meowse.exe" |
        Set-Content -LiteralPath "$out/power.log" -Encoding utf8NoBOM
}
Write-Output $out
