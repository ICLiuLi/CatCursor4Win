param([string]$Directory="$PSScriptRoot/../../../../dist/native-realtime-full",[string]$Power)
$ErrorActionPreference='Stop'
function Get-P95($Values){
    $sorted=@($Values|Sort-Object)
    if(!$sorted.Count){throw 'No samples'}
    return [Math]::Round($sorted[[Math]::Ceiling(.95*$sorted.Count)-1],3)
}
function Read-Mixed($Path,$Mode){
    $pairs=(Get-Content $Path -Raw).Trim() -split '\s+'
    $c=@{}
    for($i=0;$i -lt $pairs.Length;$i+=2){$c[$pairs[$i]]=[double]$pairs[$i+1]}
    if($c.seconds -lt 9.99 -or !$c.render_completed -or $c.render_requests -ne $c.render_completed){throw "Missing frames in $Path"}
    $hz=[int]($Mode -replace 'low','')
    if($c.target_hz -ne $hz -or $c.fps -gt $hz+.2){throw "Wrong FPS in $Path"}
    if($c.render_gpu_frames -or $c.render_native_frames -ne $c.render_completed){throw "Wrong backend in $Path"}
    [pscustomobject]@{
        fps=$c.fps;corePercent=$c.process_cpu_ms/10/$c.seconds
        privateMiB=$c.process_private_bytes/1MB;peakMiB=$c.process_peak_working_bytes/1MB
        bitmapMiB=$c.bitmap_cache_bytes/1MB;p95ms=$c.active_p95_ms
        rendered=$c.render_completed;diskHits=$c.disk_cache_hits;writes=$c.disk_cache_writes
        memoryHits=$c.render_cache_hits
    }
}
function Get-Mean($Rows,$Name){[Math]::Round(($Rows|Measure-Object -Property $Name -Average).Average,4)}
function Read-Watts($Label){
    $samples=@(Import-Csv "$Power/$Label.csv")
    if($samples.Count -ne 10){throw "Missing wattage samples $Label"}
    [pscustomobject]@{
        packageW=Get-Mean $samples packageW;boardW=Get-Mean $samples boardW
        dwmCorePercent=Get-Mean $samples dwmCorePercent;dwmEnginePercent=Get-Mean $samples dwmEnginePercent
        appEnginePercent=Get-Mean $samples appEnginePercent
    }
}
$hash=(Get-FileHash "$Directory/CatCursor.exe").Hash
if($Power -and (Get-Content "$Power/exe-sha256.txt") -ne $hash){throw 'Power run from another build'}
$trials=Import-Csv "$Directory/modes-desktop.csv"
$frames=Import-Csv "$Directory/modes-frames.csv"
if($trials.Count -ne 40 -or $frames.Count -ne 8100){throw 'Incomplete desktop suite'}
if($trials|Where-Object {[int]$_.gpuFrames -or $_.nativeFrames -ne $_.completed}){throw 'Expected CPU rendering in every desktop trial'}
$idle=if($Power){foreach($i in 0..5){Read-Watts "idle$i"}}
$result=foreach($mode in 'low30','low60','60','120'){
    $name=switch($mode){'60'{'normal-*'} '120'{'high-*'} default{'low-*'}}
    $hz=[int]($mode -replace 'low','')
    $t=@($trials|Where-Object {$_.mode -like $name -and $_.hz -eq $hz})
    $f=@($frames|Where-Object {$_.mode -like $name -and $_.hz -eq $hz})
    $seen=@($f|Where-Object desktopMs -ne '')
    $drawn=@($f|Where-Object submittedMs -ne '')
    if($t.Count -ne 10 -or $drawn.Count -ne $hz*30 -or $seen.Count -ne ($t|Measure-Object desktop -Sum).Sum){throw "Invalid sample count $mode"}
    $ms=0
    $gaps=[Collections.Generic.List[double]]::new()
    foreach($sample in ($seen|Group-Object mode,repeat)){
        $ms+=[double]$sample.Group[-1].desktopMs-[double]$sample.Group[0].desktopMs
        for($i=1;$i -lt $sample.Count;$i++){
            $gaps.Add([double]$sample.Group[$i].desktopMs-[double]$sample.Group[$i-1].desktopMs)
        }
    }
    $stats=[ordered]@{
        mode=$mode;submittedFrames=$drawn.Count;visibleFrames=$seen.Count
        refreshHz=Get-Mean $t refreshHz
        submittedFps=[Math]::Round($drawn.Count/($t|Measure-Object seconds -Sum).Sum,3)
        visibleFps=[Math]::Round(($seen.Count-$t.Count)*1000/$ms,3)
        visibleGapP95ms=Get-P95 $gaps
        merged=($t|Measure-Object merged -Sum).Sum
        desktopP95ms=Get-P95 ($seen|ForEach-Object {[double]$_.desktopMs-[double]$_.requestedMs})
        submissionP95ms=Get-P95 ($drawn|ForEach-Object {[double]$_.submittedMs-[double]$_.requestedMs})
    }
    $stats.breeds=foreach($group in ($seen|Group-Object mode)){
        $duration=0
        $pairs=@($group.Group|Group-Object repeat)
        foreach($pair in $pairs){
            $duration+=[double]$pair.Group[-1].desktopMs-[double]$pair.Group[0].desktopMs
        }
        if($pairs.Count -ne 2 -or $duration -le 0){throw 'Missing desktop repeat'}
        [ordered]@{
            cat=$group.Name.Split('-')[-1]
            fps=[Math]::Round(($group.Count-2)*1000/$duration,3)
            p95=Get-P95 ($group.Group|ForEach-Object {[double]$_.desktopMs-[double]$_.requestedMs})
        }
    }
    if($Power){
        $runs=foreach($r in 1..4){
            $key="run$r-$mode"
            $w=Read-Watts $key
            $app=Read-Mixed "$Power/$key.txt" $mode
            if($name -eq 'low-*' -and !$app.diskHits){throw "No disk hits $key"}
            foreach($prop in $w.PSObject.Properties){$app|Add-Member NoteProperty $prop.Name $prop.Value}
            $app|Add-Member NoteProperty deltaW ([Math]::Round($w.packageW+$w.boardW-
                ($idle[$r].packageW+$idle[$r].boardW+$idle[$r+1].packageW+$idle[$r+1].boardW)*.5,4))
            $app
        }
        $stats.runs=$runs
        $stats.mean=[ordered]@{}
        foreach($column in $runs[0].psobject.Properties.Name){$stats.mean[$column]=Get-Mean $runs $column}
        if($name -eq 'low-*'){
            $stats.cold=Read-Mixed "$Power/cold-$mode.txt" $mode
            $stats.coldPower=Read-Watts "cold-$mode"
        }
    }else{$stats.mixed=Read-Mixed "$Directory/benchmark-$mode.txt" $mode}
    $stats
}
[ordered]@{
    version=(Get-Item "$Directory/CatCursor.exe").VersionInfo.FileVersion
    exeSha256=$hash
    zipSha256=(Get-FileHash "$Directory/CatCursor-Windows-x64.zip").Hash
    exeBytes=(Get-Item "$Directory/CatCursor.exe").Length
    zipBytes=(Get-Item "$Directory/CatCursor-Windows-x64.zip").Length
    idle=$idle;modes=$result
}|ConvertTo-Json -Depth 8|Set-Content "$Directory/modes.json"
$json=Get-Content "$Directory/modes.json" -Raw
if($Power){
    $html=Get-Content "$PSScriptRoot/report-template.html" -Raw
    $html.Replace('/*RESULTS*/null',$json)|Set-Content "$Directory/performance.html" -Encoding utf8
}
$json|ConvertFrom-Json|ForEach-Object {$_.modes}|Format-Table mode,submittedFps,visibleFps,desktopP95ms
