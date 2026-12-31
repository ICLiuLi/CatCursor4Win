param([string]$Toolchain,[string]$Before,[switch]$OnlyMixed,[switch]$OnlyDesktop)
$ErrorActionPreference='Stop'
$root=(Resolve-Path "$PSScriptRoot/../../../..").Path
$native="$root/Windows/native"
$out="$root/dist/native-gpu-lab"
$dir=(New-Item -ItemType Directory "$out/compare120" -Force).FullName
if(!$Toolchain){$Toolchain="$root/dist/tight-follow-toolchain/llvm-mingw-20261215-ucrt-x86_64"}
$cc="$Toolchain/bin/x86_64-w64-mingw32-clang++.exe"
$flags=@('-std=c++20','-O3','-s','-static','-DUNICODE','-D_UNICODE','-DWINVER=0x0A00','-D_WIN32_WINNT=0x0A00',
    '-DCATCURSOR_FULL','-DCATCURSOR_NATIVE_FULL','-DCATCURSOR_RENDER_WORKER','-DCATCURSOR_RENDER_LIVE','-DCATCURSOR_EXPERIMENTAL_GPU',"-I$PSScriptRoot/..","-I$native")
$libs=@("$out/app.o","$out/tinfl.o",'-luser32','-lgdi32','-lshell32','-lole32','-lwindowscodecs','-lshcore','-luuid','-lwinhttp','-lbcrypt','-lversion','-lcomctl32','-lwtsapi32','-lpsapi','-ladvapi32','-ld3d11','-ldcomp','-ldxgi','-lcabinet','-ldwmapi')
function Assert-Result($step){if($LASTEXITCODE){throw "$step failed, exit $LASTEXITCODE"}}
$exe="$out/CatCursor.exe"
if($Before){$Before=(Resolve-Path -LiteralPath $Before).Path}
Push-Location $dir
try{
    if(!$OnlyMixed){
        Remove-Item -LiteralPath "$dir/desktop-sha256.txt" -ErrorAction SilentlyContinue
        & $cc @flags "$root/Windows/tests/measure-desktop.cpp" @libs -o desktop.exe
        Assert-Result desktopBuild
        & .\desktop.exe frames.csv --compare120 | Tee-Object -FilePath desktop.csv
        Assert-Result desktop
        & $cc @flags -DPET_STAGE_PROFILE -mwindows -municode "$native/main.cpp" @libs -o profile.exe
        Assert-Result profileBuild
        $process=Start-Process -FilePath "$dir/profile.exe" -WorkingDirectory $dir -ArgumentList '--benchmark 120' -WindowStyle Hidden -Wait -PassThru
        if($process.ExitCode){throw 'profile error'}
        Copy-Item profile.csv after-profile.csv -Force
        Copy-Item benchmark.txt after-profile.txt -Force
        (Get-FileHash $exe).Hash|Set-Content desktop-sha256.txt
    }
    if(!$OnlyDesktop){
        Remove-Item -LiteralPath "$dir/mixed-sha256.txt","$dir/before-sha256.txt" -ErrorAction SilentlyContinue
        & $cc -std=c++20 -O2 -static "$PSScriptRoot/engine-sample.cpp" -lpdh -o sample.exe
        Assert-Result sampler
        $session=(Get-Process -Id $PID).SessionId
        $dwm=(Get-Process -Name dwm|Where-Object SessionId -eq $session).Id
        if(!$dwm){throw 'No DWM for this session'}
        $order=if($Before){@('cpu','old','gpu','old','gpu','cpu','gpu','cpu','old')}else{@('cpu','gpu','gpu','cpu')}
        $index=0
        foreach($backend in $order){
            $index++
            $file=if($backend -eq 'old'){$Before}else{$exe}
            $argument=if($backend -eq 'cpu'){'cpu120'}else{'120'}
            $key="$backend-$index"
            $app=Start-Process -FilePath $file -ArgumentList "--benchmark $argument" -WindowStyle Hidden -WorkingDirectory $dir -PassThru
            & .\sample.exe $app.Id $dwm | Set-Content "$key.csv"
            $rc=$LASTEXITCODE
            $app.WaitForExit()
            if($app.ExitCode -or $rc){throw "Trial failed $key"}
            Move-Item -LiteralPath benchmark.txt -Destination "$key.txt" -Force
            Write-Output "Finished $key"
        }
        (Get-FileHash $exe).Hash|Set-Content mixed-sha256.txt
        if($Before){(Get-FileHash $Before).Hash|Set-Content before-sha256.txt}
    }
}finally{Pop-Location}
