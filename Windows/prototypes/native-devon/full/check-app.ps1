param([string]$Toolchain,[switch]$CompatibilityAsset,[string]$PackageDirectory)
$ErrorActionPreference='Stop'
$root=(Resolve-Path "$PSScriptRoot/../../../..").Path
$native="$root/Windows/native"
if(!$Toolchain){$Toolchain="$root/dist/tight-follow-toolchain/llvm-mingw-20261215-ucrt-x86_64"}
$tools=(Resolve-Path "$Toolchain/bin").Path
$out="$root/dist/native-realtime-full"
if(!$PackageDirectory){$PackageDirectory=$out}
$case=(New-Item -ItemType Directory -Force "$out/regression").FullName
$cc="$tools/x86_64-w64-mingw32-clang++.exe"
$rc="$tools/x86_64-w64-mingw32-windres.exe"
$flags=@('-std=c++20','-O2','-s','-static','-DUNICODE','-D_UNICODE','-DWINVER=0x0A00','-D_WIN32_WINNT=0x0A00',"-I$native","-I$PSScriptRoot/..")
$libs=@("$out/app.o","$out/tinfl.o",'-luser32','-lgdi32','-lshell32','-lole32','-lwindowscodecs','-lshcore','-luuid','-lwinhttp','-lbcrypt','-lversion','-lcomctl32','-lwtsapi32','-lpsapi','-ladvapi32','-lcabinet')
function Assert-ToolSuccess($stage){if($LASTEXITCODE){throw "$stage failed with exit code $LASTEXITCODE"}}
Push-Location $case
$previous=$env:MEOWSE_TEST_FIXTURES
try{
    foreach($brand in 'legacy','meowse'){
        $defines=@()
        if($brand -eq 'meowse'){$defines+='--define=MEOWSE_FIXTURE'}
        & $rc -i "$root/Windows/tests/fixture.rc" -O coff -o "$brand.o" @defines
        Assert-ToolSuccess resource
        & $cc @flags -municode "$root/Windows/tests/fixture-process.cpp" "$brand.o" -luser32 -o "$brand-fixture.exe"
        Assert-ToolSuccess fixture
    }
    Copy-Item 'legacy-fixture.exe' 'CatCursor.exe' -Force
    Copy-Item "$out/Meowse.exe" 'Meowse.exe' -Force
    $env:MEOWSE_TEST_FIXTURES=$case
    & $cc @flags -DCATCURSOR_FULL -DCATCURSOR_RENDER_WORKER -DCATCURSOR_NATIVE_FULL -DCATCURSOR_UNIFIED_PACKAGE "$root/Windows/tests/verify-runtime.cpp" @libs -o verify-runtime.exe
    Assert-ToolSuccess runtime
    & .\verify-runtime.exe
    Assert-ToolSuccess runtime
    & $cc @flags -municode "$root/Windows/tests/verify-updates.cpp" "$out/tinfl.o" -lbcrypt -lwinhttp -lversion -o verify-updates.exe
    Assert-ToolSuccess updates
    $digest=(Get-FileHash "$PackageDirectory/Meowse-Windows-x64.zip").Hash.ToLowerInvariant()
    & .\verify-updates.exe --unified-package $PackageDirectory $digest
    Assert-ToolSuccess unifiedPackage
    if($CompatibilityAsset){
        $compat="$PackageDirectory/v1-upgrade"
        $digest=(Get-FileHash "$compat/Meowse-Windows-x64-Full.zip").Hash.ToLowerInvariant()
        & .\verify-updates.exe --full-package $compat $digest
        Assert-ToolSuccess compatibilityAsset
    }
    & $cc @flags "$root/Windows/tests/verify-update-ui.cpp" @libs -o verify-ui.exe
    Assert-ToolSuccess ui
    & .\verify-ui.exe $case
    Assert-ToolSuccess ui
    & $cc @flags -DCATCURSOR_FULL -DCATCURSOR_RENDER_WORKER -DCATCURSOR_NATIVE_FULL -DCATCURSOR_UNIFIED_PACKAGE -DCATCURSOR_BRAND_MEOWSE "$root/Windows/tests/verify-update-ui.cpp" @libs -o verify-ui-full.exe
    Assert-ToolSuccess fullDialog
    & .\verify-ui-full.exe $out
    Assert-ToolSuccess fullDialog
    $defs=@('-DCATCURSOR_FULL','-DCATCURSOR_RENDER_WORKER','-DCATCURSOR_RENDER_LIVE','-DCATCURSOR_NATIVE_FULL','-DCATCURSOR_UNIFIED_PACKAGE')
    & $cc @flags @defs "$PSScriptRoot/verify-modes.cpp" @libs -o verify-modes.exe
    Assert-ToolSuccess modes
    foreach($fps in 30,60){
        $test=(New-Item -ItemType Directory -Path "modes-$fps-$([guid]::NewGuid().ToString('N').Substring(0,8))").FullName
        Copy-Item -LiteralPath verify-modes.exe -Destination "$test/fixture.exe"
        & "$test/fixture.exe" --fixture $fps
        Assert-ToolSuccess modes
        for($i=0;$i -lt 100 -and !(Test-Path "$test/installed.pass");$i++){Start-Sleep -Milliseconds 200}
        if(!(Test-Path "$test/installed.pass")){throw "Low-power installation fixture failed in $test"}
        Write-Output "PASS install low $fps clears both cache segments, persist, switch FPS, reuse cache without startup"
    }
    $test=(New-Item -ItemType Directory -Path "update-cache-$([guid]::NewGuid().ToString('N').Substring(0,8))").FullName
    Copy-Item -LiteralPath verify-modes.exe -Destination "$test/fixture.exe"
    & "$test/fixture.exe" --replace 60
    Assert-ToolSuccess updateCache
    for($i=0;$i -lt 100 -and !(Test-Path "$test/installed.pass");$i++){Start-Sleep -Milliseconds 200}
    if(!(Test-Path "$test/installed.pass")){throw "Update cache fixture failed in $test"}
    Write-Output 'PASS same-version replacement clears cache on installation launch'
}finally{
    $env:MEOWSE_TEST_FIXTURES=$previous
    Pop-Location
}
