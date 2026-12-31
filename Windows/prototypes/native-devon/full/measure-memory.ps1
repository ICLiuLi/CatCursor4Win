# Each ten-second trial uses a fresh process of the packaged CPU build.
param([string]$Directory="$PSScriptRoot/../../../../dist/native-realtime-full")
$ErrorActionPreference='Stop'
$exe=(Resolve-Path "$Directory/CatCursor.exe").Path
$run=(New-Item -ItemType Directory -Path (Join-Path $Directory ("memory-"+(Get-Date -Format 'yyyyMMdd-HHmmss')))).FullName
$result=(New-Item -ItemType Directory -Path "$run/results").FullName
(Get-FileHash $exe).Hash|Set-Content "$result/exe-sha256.txt"
function Invoke-CatCursorTrial([string]$mode,[int]$repeat){
    $process=Start-Process -FilePath $exe -ArgumentList "--benchmark $mode" -WorkingDirectory $run -WindowStyle Hidden -PassThru -Wait
    if($process.ExitCode){throw "Trial failed $mode"}
    $file="$result/$repeat-$mode.txt"
    Move-Item -LiteralPath "$run/benchmark.txt" -Destination $file
    $fields=(Get-Content $file -Raw).Trim() -split '\s+'
    $c=@{}
    for($i=0;$i -lt $fields.Length;$i+=2){$c[$fields[$i]]=[double]$fields[$i+1]}
    $expectedHz=[int]($mode -replace '[^0-9]','')
    if(!$c.render_completed -or !$c.before_mode_bytes -or !$c.after_mode_bytes -or $c.target_hz -ne $expectedHz -or
        $c.render_gpu_frames -or $c.render_native_frames -ne $c.render_completed -or
        ($mode.StartsWith('low') -and $repeat -gt 0 -and !$c.disk_cache_hits)){throw "Unexpected pipeline $mode"}
    [pscustomobject]@{mode=$mode;repeat=$repeat;target=$expectedHz;fps=$c.fps;
        beforeMiB=$c.before_mode_bytes/1MB;afterMiB=$c.after_mode_bytes/1MB;
        privateMiB=$c.process_private_bytes/1MB;bitmapMiB=$c.bitmap_cache_bytes/1MB;
        corePercent=$c.process_cpu_ms/10/$c.seconds;diskHits=$c.disk_cache_hits}
}
$null=Invoke-CatCursorTrial 'low60' 0
$raw=foreach($round in 1,2){
    $order=@('low30','low60','60','120')
    if($round -eq 2){[array]::Reverse($order)}
    foreach($mode in $order){Invoke-CatCursorTrial $mode $round}
}
$raw|Export-Csv "$result/trials.csv"
$means=foreach($group in ($raw|Group-Object mode)){
    $row=[ordered]@{mode=$group.Name}
    foreach($field in 'fps','beforeMiB','afterMiB','privateMiB','bitmapMiB','corePercent'){
        $row[$field]=[Math]::Round(($group.Group|Measure-Object -Property $field -Average).Average,3)
    }
    [pscustomobject]$row
}
$means|Export-Csv "$result/means.csv"
$means|Format-Table
$result
