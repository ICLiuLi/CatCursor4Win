param([string]$Directory="$PSScriptRoot/../../../../dist/native-gpu-lab/compare120")
$ErrorActionPreference='Stop'
function Mean($rows,$column){ [math]::Round(($rows|Measure-Object $column -Average).Average,3) }
function Percentile95($samples){
    $ordered=@($samples|Sort-Object)
    $ordered[[math]::Ceiling(.95*$ordered.Count)-1]
}
function Read-Stats($file){
    $pairs=(Get-Content $file -Raw).Trim() -split '\s+'
    $values=@{}
    for($i=0;$i -lt $pairs.Count;$i+=2){ $values[$pairs[$i]]=[double]$pairs[$i+1] }
    $values
}
$old=Test-Path "$Directory/before-sha256.txt"
if((Get-Content "$Directory/mixed-sha256.txt") -ne (Get-Content "$Directory/desktop-sha256.txt")){throw 'Different builds'}
$order=if($old){'cpu','old','gpu','old','gpu','cpu','gpu','cpu','old'}else{'cpu','gpu','gpu','cpu'}
$trials=for($i=0;$i -lt $order.Count;$i++){
    $backend=$order[$i]
    $base="$Directory/$backend-$($i+1)"
    $b=Read-Stats "$base.txt"
    $s=Import-Csv "$base.csv"
    $path=if($backend -eq 'cpu'){'render_native_frames'}else{'render_gpu_frames'}
    if($b.target_hz -ne 120 -or !$b.render_completed -or $b[$path] -ne $b.render_completed -or $s.Count -ne 8){throw "Invalid trial $base"}
    [pscustomobject]@{
        Backend=$backend; FPS=$b.fps; ActiveP95=$b.active_p95_ms; CorePct=$b.process_cpu_ms/10/$b.seconds
        PrivateMiB=$b.process_private_bytes/1MB; AppGPU=Mean $s busiestPercent; DWM=Mean $s dwmBusiestPercent
        DedicatedMiB=Mean $s dedicatedMiB; DrawMs=$b.render_total_ms/$b.render_completed
    }
}
$trials | Group-Object Backend | ForEach-Object {
    $row=[ordered]@{Backend=$_.Name}
    foreach($key in ($trials[0].PSObject.Properties.Name|Select-Object -Skip 1)){ $row[$key]=Mean $_.Group $key }
    [pscustomobject]$row
} | Format-Table -AutoSize | Out-String -Width 180
$desktop=Import-Csv "$Directory/desktop.csv"
$frames=Import-Csv "$Directory/frames.csv"
$results=foreach($backend in 'cpu','gpu'){
    $t=@($desktop|Where-Object mode -like "$backend-*")
    $f=@($frames|Where-Object mode -like "$backend-*")
    $seen=@($f|Where-Object desktopMs)
    $groups=@($seen|Group-Object mode,repeat)
    $seconds=($t|Measure-Object seconds -Sum).Sum
    if($t.Count -ne 10 -or $groups.Count -ne 10 -or $f.Count -ne 3600 -or ($f|Where-Object {!$_.submittedMs}) -or
        $seen.Count -ne ($t|Measure-Object desktop -Sum).Sum){throw "Incomplete desktop trials for $backend"}
    $gaps=foreach($g in $groups){
        $r=$g.Group
        for($i=1;$i -lt $r.Count;$i++){[double]$r[$i].desktopMs-[double]$r[$i-1].desktopMs}
    }
    [pscustomobject]@{
        Backend=$backend; Hz=Mean $t refreshHz; SubmittedFPS=[math]::Round($f.Count/$seconds,3)
        Seen=$seen.Count; DesktopFPS=[math]::Round(1000/($gaps|Measure-Object -Average).Average,3)
        SubmitP95=Percentile95 ($f|ForEach-Object {[double]$_.submittedMs-[double]$_.requestedMs})
        DesktopP95=Percentile95 ($seen|ForEach-Object {[double]$_.desktopMs-[double]$_.requestedMs})
        GapP95=Percentile95 $gaps; Merged=($t|Measure-Object merged -Sum).Sum
    }
}
$results|Format-Table -AutoSize|Out-String -Width 180
