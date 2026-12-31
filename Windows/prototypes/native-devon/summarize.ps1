param([string]$Directory="$PSScriptRoot/../../../dist/native-devon")
$ErrorActionPreference='Stop'
function Get-Percentile95($Samples){
    $ordered=@($Samples|Sort-Object)
    if(!$ordered.Count){throw 'No samples'}
    [Math]::Round($ordered[[int][Math]::Ceiling($ordered.Count*.95)-1],3)
}
function Read-Counters($Path){
    $fields=(Get-Content $Path -Raw).Trim() -split '\s+'
    $values=@{}
    for($i=0;$i -lt $fields.Length;$i+=2){$values[$fields[$i]]=[double]$fields[$i+1]}
    return $values
}
$trials=Import-Csv "$Directory/desktop.csv"
$frames=Import-Csv "$Directory/frames.csv"
$results=foreach($hz in 60,120){
    $runs=@($trials|Where-Object hz -eq $hz)
    $rows=@($frames|Where-Object hz -eq $hz)
    $seen=@($rows|Where-Object desktopMs -ne '')
    $submitted=@($rows|Where-Object submittedMs -ne '')
    $duration=($runs|Measure-Object seconds -Sum).Sum
    # A final present can land after the submission timer stops. Measure
    # intervals between the first and last observed desktop frames per run.
    $visibleMs=0
    foreach($run in $runs){
        $sample=@($seen|Where-Object repeat -eq $run.repeat)
        if($sample.Count -lt 2){throw 'Missing desktop timestamps'}
        $visibleMs+=[double]$sample[-1].desktopMs-[double]$sample[0].desktopMs
    }
    if($runs.Count -ne 2 -or $rows.Count -ne $hz*6 -or $submitted.Count -ne $rows.Count -or
        $seen.Count -ne ($runs|Measure-Object desktop -Sum).Sum){throw "Incomplete desktop trace $hz"}
    $app=Read-Counters "$Directory/benchmark-$hz.txt"
    if($app.render_native_frames -ne $app.render_completed -or !$app.render_completed -or $app.render_gpu_frames){throw 'Wrong render backend'}
    [ordered]@{
        target=$hz
        refreshHz=[Math]::Round([double]$runs[0].refreshHz,3)
        drawMs=[Math]::Round(($runs|Measure-Object renderMeanMs -Average).Average,3)
        submissionsPerSec=[Math]::Round($submitted.Count/$duration,3)
        visiblePerSec=[Math]::Round(($seen.Count-$runs.Count)*1000/$visibleMs,3)
        submitP95Ms=Get-Percentile95 ($submitted|ForEach-Object {[double]$_.submittedMs-[double]$_.requestedMs})
        desktopP95Ms=Get-Percentile95 ($seen|ForEach-Object {[double]$_.desktopMs-[double]$_.requestedMs})
        visibleFrames=$seen.Count
        submittedFrames=$submitted.Count
        mixedFps=$app.fps
        mixedCpuCores=[Math]::Round($app.process_cpu_ms/$app.seconds/1000,4)
        mixedPrivateMiB=[Math]::Round($app.process_private_bytes/1MB,3)
        mixedPeakWorkingMiB=[Math]::Round($app.process_peak_working_bytes/1MB,3)
        mixedBitmapMiB=[Math]::Round($app.bitmap_cache_bytes/1MB,3)
    }
}
$scales=if(Test-Path "$Directory/scale.csv"){
    Import-Csv "$Directory/scale.csv" |Group-Object scale|Sort-Object {[int]$_.Name}|ForEach-Object {
        $ms=@($_.Group|ForEach-Object {[int]$_.microseconds/1000})
        [ordered]@{pixelsPerUnit=[int]$_.Name/5000;frames=$ms.Count;drawMs=[Math]::Round(($ms|Measure-Object -Average).Average,3);p95Ms=Get-Percentile95 $ms}
    }
}
$exe="$Directory/Meowse-Devon.exe"
[ordered]@{
    exeBytes=(Get-Item $exe).Length
    zipBytes=(Get-Item "$Directory/Meowse-Devon-x64.zip").Length
    exeSha256=(Get-FileHash $exe).Hash
    desktop=$results
    scale=$scales
}|ConvertTo-Json -Depth 5|Tee-Object -FilePath "$Directory/summary.json"
