# Hardware-specific, run after build.ps1 -Full. No desktop duplication during
# wattage runs. The app and DWM still submit and composite the moving overlays.
param([string]$Toolchain,[string]$Directory="$PSScriptRoot/../../../../dist/native-realtime-full",[string]$Executable)
$ErrorActionPreference='Stop'
$root=(Resolve-Path "$PSScriptRoot/../../../..").Path
if(!$Toolchain){$Toolchain="$root/dist/tight-follow-toolchain/llvm-mingw-20261215-ucrt-x86_64"}
$cc="$Toolchain/bin/x86_64-w64-mingw32-clang++.exe"
$dir=(New-Item -ItemType Directory -Path (Join-Path $Directory ("watts-"+(Get-Date -Format 'yyyyMMdd-HHmmss')))).FullName
if(!$Executable){$Executable="$Directory/Meowse.exe"}
Copy-Item -LiteralPath $Executable -Destination "$dir/CatCursor.exe"
& $cc -std=c++20 -O2 -static "$PSScriptRoot/meter.cpp" -lpdh -o "$dir/meter.exe"
if($LASTEXITCODE){throw 'Sensor tool build failed'}
Push-Location $dir
try{
    $raw=New-Item -ItemType Directory -Path 'results'
    $session=(Get-Process -Id $PID).SessionId
    $dwm=(Get-Process -Name dwm|Where-Object SessionId -eq $session).Id
    if(!$dwm){throw 'No compositor in the current session'}
    (Get-FileHash .\CatCursor.exe).Hash|Set-Content results/exe-sha256.txt
    function Measure-CatCursorMode([string]$Name,[string]$Mode){
        $rows=& .\meter.exe $Mode $dwm
        if($LASTEXITCODE){throw "Sensor or application failed $Name"}
        $rows|Set-Content "results/$Name.csv"
        if($Mode -ne 'idle'){
            if(!(Test-Path benchmark.txt)){throw "Missing app counters $Name"}
            Move-Item -LiteralPath benchmark.txt -Destination "results/$Name.txt"
        }
        $samples=@($rows|ConvertFrom-Csv)
        if($samples.Count -ne 10){throw "Incomplete samples $Name"}
        $pkg=($samples|Measure-Object packageW -Average).Average
        $gpu=($samples|Measure-Object boardW -Average).Average
        "$Name package=$([math]::Round($pkg,2)) W board=$([math]::Round($gpu,2)) W"
    }
    # Two independent first-run measurements and one common warmed corpus.
    Measure-CatCursorMode 'idle0' 'idle'
    Measure-CatCursorMode 'cold-low30' 'low30'
    Rename-Item -LiteralPath test-cache -NewName first30
    Measure-CatCursorMode 'cold-low60' 'low60'
    Measure-CatCursorMode 'warmup-low30' 'low30'
    Measure-CatCursorMode 'idle1' 'idle'
    # Balanced ordering: each mode appears at every position once.
    $order=@(@('low30','low60','120','60'),@('low60','60','low30','120'),
             @('60','120','low60','low30'),@('120','low30','60','low60'))
    for($r=0;$r -lt $order.Length;$r++){
        foreach($mode in $order[$r]){Measure-CatCursorMode "run$($r+1)-$mode" $mode}
        Measure-CatCursorMode "idle$($r+2)" 'idle'
    }
    Get-ChildItem test-cache -File|Select-Object Name,Length|Export-Csv "results/cache-size.csv"
    Write-Output $raw.FullName
}finally{Pop-Location}
