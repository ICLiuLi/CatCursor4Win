# Run after Windows/build.ps1. Read both source and embedded tables in one test executable.
param([string]$Toolchain)
$ErrorActionPreference='Stop'
$root=(Resolve-Path "$PSScriptRoot/../../..").Path
if(!$Toolchain){$Toolchain="$root/dist/tight-follow-toolchain/llvm-mingw-20261215-ucrt-x86_64"}
$lab=(New-Item -ItemType Directory -Force "$root/dist/profile-render").FullName
$cc="$Toolchain/bin/x86_64-w64-mingw32-clang++.exe"
$out="$root/dist/native-realtime-full"
$flags=@('-std=c++20','-O3','-s','-static','-DUNICODE','-D_UNICODE','-DWINVER=0x0A00','-D_WIN32_WINNT=0x0A00',
    '-DCATCURSOR_FULL','-DCATCURSOR_NATIVE_FULL','-DCATCURSOR_UNIFIED_PACKAGE','-DCATCURSOR_RENDER_WORKER',
    '-DCATCURSOR_RENDER_LIVE',"-I$root/Windows/prototypes/native-devon","-I$root/Windows/native")
$libs=@("$out/app.o","$out/tinfl.o",'-luser32','-lgdi32','-lshell32','-lole32','-lwindowscodecs',
    '-lshcore','-luuid','-lwinhttp','-lbcrypt','-lversion','-lcomctl32','-lwtsapi32','-lpsapi','-ladvapi32','-lcabinet')
& $cc @flags "$PSScriptRoot/load.cpp" @libs -o "$lab/load.exe"
if($LASTEXITCODE){throw 'Loader test build failed'}
foreach($version in 'DV01','DV02'){
    $rows=& "$lab/load.exe" $version
    if($LASTEXITCODE){throw 'Loader test failed'}
    $rows | Set-Content "$lab/load-$version.csv" -Encoding utf8
}
