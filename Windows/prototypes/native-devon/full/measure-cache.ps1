# Run after ../build.ps1 -Full. Uses the same resources and toolchain.
param([string]$Toolchain)
$ErrorActionPreference='Stop'
$root=(Resolve-Path "$PSScriptRoot/../../../..").Path
$native="$root/Windows/native"
$out="$root/dist/native-realtime-full"
if(!$Toolchain){$Toolchain="$root/dist/tight-follow-toolchain/llvm-mingw-20261215-ucrt-x86_64"}
$cc="$Toolchain/bin/x86_64-w64-mingw32-clang++.exe"
$flags=@('-std=c++20','-O3','-s','-static','-DUNICODE','-D_UNICODE','-DWINVER=0x0A00','-D_WIN32_WINNT=0x0A00',
        '-DCATCURSOR_FULL','-DCATCURSOR_NATIVE_FULL','-DCATCURSOR_RENDER_WORKER','-DCATCURSOR_RENDER_LIVE',"-I$PSScriptRoot/..","-I$native")
$libs=@("$out/app.o","$out/tinfl.o",'-luser32','-lgdi32','-lshell32','-lole32','-lwindowscodecs','-lshcore','-luuid','-lwinhttp','-lbcrypt','-lversion','-lcomctl32','-lwtsapi32','-lpsapi','-ladvapi32','-ld3d11','-ldcomp','-ldxgi','-lcabinet')
& $cc @flags "$PSScriptRoot/measure-cache.cpp" @libs -o "$out/measure-cache.exe"
if($LASTEXITCODE){throw 'Cache test build failed. Run build.ps1 -Full first.'}
& "$out/measure-cache.exe" | Tee-Object -FilePath "$out/cache.csv"
if($LASTEXITCODE){throw 'Cache test failed'}
