# Dot-source with a per-run output directory created by the caller.
param([string]$Toolchain,[string]$BuildDirectory,[string]$Out)
$root=(Resolve-Path "$PSScriptRoot/../../..").Path
if(!$Toolchain){$Toolchain="$root/dist/tight-follow-toolchain/llvm-mingw-20261215-ucrt-x86_64"}
if(!$BuildDirectory){$BuildDirectory="$root/dist/native-realtime-full"}
$toolBin=(Resolve-Path -LiteralPath "$Toolchain/bin").Path
$compiler="$toolBin/x86_64-w64-mingw32-clang++.exe"
$flags=@('-std=c++20','-O3','-static','-DUNICODE','-D_UNICODE','-DWINVER=0x0A00','-D_WIN32_WINNT=0x0A00',
    '-DCATCURSOR_FULL','-DCATCURSOR_NATIVE_FULL','-DCATCURSOR_RENDER_WORKER','-DCATCURSOR_RENDER_LIVE',
    '-DCATCURSOR_UNIFIED_PACKAGE',"-I$root/Windows/native","-I$root/Windows/prototypes/native-devon")
$libs=@("$BuildDirectory/app.o","$BuildDirectory/tinfl.o",'-luser32','-lgdi32','-lshell32','-lole32',
    '-lwindowscodecs','-lshcore','-luuid','-lwinhttp','-lbcrypt','-lversion','-lcomctl32','-lwtsapi32',
    '-lpsapi','-ladvapi32','-lcabinet')
function New-TechnicalProbe([string]$Source,[string]$Name,[string[]]$Options=@(),[switch]$Standalone){
    $linked=@(if($Standalone){'-lcabinet'}else{$libs})
    & $compiler @flags @Options $Source @linked -o "$Out/$Name.exe"
    if($LASTEXITCODE){throw "$Name build failed ($LASTEXITCODE)"}
}
function Invoke-TechnicalProbe([string]$Name,[string]$Csv,[string[]]$Arguments=@()){
    Push-Location -LiteralPath $Out
    try{
        & "./$Name.exe" @Arguments | Set-Content -LiteralPath $Csv -Encoding utf8NoBOM
        if($LASTEXITCODE){throw "$Name failed ($LASTEXITCODE)"}
    }finally{Pop-Location}
}
