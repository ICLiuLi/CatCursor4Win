param([string]$Toolchain,[switch]$Full,[switch]$TestUI,[switch]$Test,[switch]$Measure,[switch]$Preview,[switch]$ExperimentalGpu,[switch]$Power,[switch]$CompatibilityAsset)
$ErrorActionPreference='Stop'
if($Power){$Full=$true;$Measure=$true}
if($ExperimentalGpu -and (!$Full -or $TestUI -or $Test -or $Measure -or $Preview)){throw 'Use -Full -ExperimentalGpu only for the isolated compare120 experiment'}
if($CompatibilityAsset -and (!$Full -or $ExperimentalGpu)){throw 'The compatibility asset requires the production build'}
$production=$Full -and !$ExperimentalGpu
if($production){
    $Test=$true
    $CompatibilityAsset=$true
}
$root=(Resolve-Path "$PSScriptRoot/../../..").Path
$native="$root/Windows/native"
if(!$Toolchain){$Toolchain="$root/dist/tight-follow-toolchain/llvm-mingw-20261215-ucrt-x86_64"}
$folder=if($ExperimentalGpu){'native-gpu-lab'}elseif($Full){'native-realtime-full'}else{'native-devon'}
$out=(New-Item -ItemType Directory -Force "$root/dist/$folder").FullName
$appName=if($production){'Meowse'}elseif($Full){'CatCursor'}else{'Meowse-Devon'}
$exe="$out/$appName.exe"
$packageDir=$out
$lock=$null
function Assert-BuildSuccess([string]$stage){if($LASTEXITCODE){throw "$stage failed with exit code $LASTEXITCODE"}}
function Remove-PackageFile([string]$path){
    if(Test-Path -LiteralPath $path){Remove-Item -LiteralPath $path -Force}
}
Push-Location $native
try{
    if($production){
        $lock=[IO.File]::Open("$out/release-build.lock",'OpenOrCreate','Write','None')
        $packages=@('Meowse-Windows-x64.zip','v1-upgrade/Meowse-Windows-x64-Full.zip')
        foreach($package in $packages){Remove-PackageFile "$out/$package"}
        $packageDir=(New-Item -ItemType Directory -Path "$out/candidate-$([guid]::NewGuid().ToString('N'))").FullName
        & "$root/Windows/tests/technical/T01/run.ps1"
        & "$root/Windows/tests/technical/T02/run.ps1" -Toolchain $Toolchain
    }
    $tools=(Resolve-Path "$Toolchain/bin").Path
    $rc=(Get-Content app.rc -Raw).Replace('../../dist/native-full/frames.bin',"$PSScriptRoot/devon.motion".Replace('\','/')) -replace '(?m)^105 RCDATA .*',''
    $cxx="$tools/x86_64-w64-mingw32-clang++.exe"
    if($Full){
        & $cxx -std=c++20 -O2 -s -static -mwindows -municode -DUNICODE -D_UNICODE update_install.cpp -luser32 -lshell32 -lversion -o "$out/CatCursorUpdate.exe"
        Assert-BuildSuccess updater
        $rc=Get-Content app.rc -Raw
        if($ExperimentalGpu){
            & $cxx -std=c++20 -O2 -static -municode "$PSScriptRoot/../full-render/compile-devon.cpp" -ld3dcompiler_47 -o "$out/shaders.exe"
            Assert-BuildSuccess shaderCompiler
            & "$out/shaders.exe" "$PSScriptRoot/../full-render/devon.hlsl" "$out/coat.cso" --native
            Assert-BuildSuccess material
            & "$out/shaders.exe" "$PSScriptRoot/full/present.hlsl" "$out/present.cso" --layers
            Assert-BuildSuccess composition
            $rc+="`n161 RCDATA `"$($out.Replace('\','/'))/coat.cso`"`n162 RCDATA `"$($out.Replace('\','/'))/present.cso`"`n"
        }
        $breeds=@('black','orange','silver','devon','longhair')
        $packed="$out/motion"
        $packArgs=@("$PSScriptRoot/full/pack-motion.py",$packed)+$breeds
        if(Get-Command py -ErrorAction SilentlyContinue){ & py -3 @packArgs }
        else{ & python @packArgs }
        Assert-BuildSuccess packMotion
        $rc=$rc.Replace('../../dist/native-full/frames.bin',"$packed/black.motion".Replace('\','/')).Replace('../../dist/native-full/CatCursorUpdate.exe',"$out/CatCursorUpdate.exe".Replace('\','/'))
        $id=112
        foreach($name in $breeds[1..($breeds.Count-1)]){
            $rc+="`n$id RCDATA `"$($packed.Replace('\','/'))/$name.motion`"`n"
            $id+=10
        }
    }
    $rc|Set-Content "$out/app.rc" -Encoding utf8NoBOM
    $rcFlags=@('--codepage=65001','-I',$native,'-D','CATCURSOR_FULL','-i',"$out/app.rc",'-O','coff')
    if($production){$rcFlags+=@('-D','CATCURSOR_UNIFIED_PACKAGE','-D','CATCURSOR_BRAND_MEOWSE')}
    & "$tools/x86_64-w64-mingw32-windres.exe" @rcFlags -o "$out/app.o"
    Assert-BuildSuccess resource
    & "$tools/x86_64-w64-mingw32-clang.exe" -O2 -c third_party/miniz_tinfl.c -o "$out/tinfl.o"
    Assert-BuildSuccess tinfl
    $cxx="$tools/x86_64-w64-mingw32-clang++.exe"
    $flags=@('-std=c++20','-O3','-s','-static','-DUNICODE','-D_UNICODE','-DWINVER=0x0A00','-D_WIN32_WINNT=0x0A00',
        '-DCATCURSOR_FULL','-DCATCURSOR_RENDER_WORKER','-DCATCURSOR_RENDER_LIVE',"-I$PSScriptRoot","-I$native")
    $flags+=if($Full){'-DCATCURSOR_NATIVE_FULL'}else{'-DCATCURSOR_NATIVE_DEVON'}
    if($production){$flags+=@('-DCATCURSOR_UNIFIED_PACKAGE','-DCATCURSOR_BRAND_MEOWSE')}
    $libs=@("$out/tinfl.o",'-luser32','-lgdi32','-lshell32','-lole32','-lwindowscodecs','-lshcore','-luuid','-lwinhttp','-lbcrypt','-lversion','-lcomctl32','-lwtsapi32','-lpsapi','-ladvapi32')
    if($Full){$libs+='-lcabinet'}
    if($ExperimentalGpu){$flags+='-DCATCURSOR_EXPERIMENTAL_GPU';$libs+=@('-ld3d11','-ldcomp','-ldxgi')}
    & $cxx @flags -municode -c main.cpp -o "$out/main.o"
    Assert-BuildSuccess compile
    & $cxx @flags -mwindows -municode "$out/main.o" "$out/app.o" @libs -o $exe
    Assert-BuildSuccess app
    $imports=& "$tools/llvm-objdump.exe" -p $exe
    Assert-BuildSuccess imports
    $dlls=$imports|Select-String 'DLL Name:'|ForEach-Object {$_.Line.Trim()}
    if(!$dlls -or ($dlls -match 'node|skia')){throw 'Unexpected renderer imports'}
    if(!$ExperimentalGpu -and ($dlls -match 'd3d11|dcomp|dxgi|d3dcompiler')){throw 'GPU dependency in CPU build'}
    $dlls|Set-Content "$out/imports.txt"
    $zip=if($production){"$packageDir/Meowse-Windows-x64.zip"}elseif($Full){"$out/CatCursor-Windows-x64-Full.zip"}else{"$out/Meowse-Devon-x64.zip"}
    $licenses=@("$root/LICENSE","$native/third_party/THIRD-PARTY-NOTICES.txt","$native/third_party/miniz-LICENSE.txt")
    Compress-Archive -LiteralPath (@($exe)+$licenses) -DestinationPath $zip -Force
    if($CompatibilityAsset){
        # The v1 updater checks the fourth ProductVersion component.
        # Relink the same program and motions with the old marker.
        $compat=(New-Item -ItemType Directory -Force "$out/v1-upgrade").FullName
        & "$tools/x86_64-w64-mingw32-windres.exe" @rcFlags -D CATCURSOR_COMPAT_FULL_ASSET -o "$compat/app.o"
        Assert-BuildSuccess compatibilityResource
        & $cxx @flags -mwindows -municode "$out/main.o" "$compat/app.o" @libs -o "$compat/Meowse.exe"
        Assert-BuildSuccess compatibilityLink
        $compatPackage=(New-Item -ItemType Directory -Force "$packageDir/v1-upgrade").FullName
        Compress-Archive -LiteralPath (@("$compat/Meowse.exe")+$licenses) -DestinationPath "$compatPackage/Meowse-Windows-x64-Full.zip" -Force
    }
    if(!$production){Get-Item $exe,$zip|Select-Object Name,Length}
    if($Full -and ($Test -or $Measure -or $Preview)){
        & "$PSScriptRoot/full/check-app.ps1" -Toolchain $Toolchain -CompatibilityAsset:$CompatibilityAsset -PackageDirectory $packageDir
    }elseif($TestUI -or $Test -or $Preview -or $Measure){
        & $cxx @flags "$root/Windows/tests/verify-update-ui.cpp" "$out/app.o" @libs -o "$out/verify-ui.exe"
        Assert-BuildSuccess dialog
        & "$out/verify-ui.exe" $out
        Assert-BuildSuccess dialog
    }
    if($Test -or $Preview -or $Measure){
        $check=if($Full){"$PSScriptRoot/full/verify.cpp"}else{"$PSScriptRoot/verify.cpp"}
        & $cxx @flags $check "$out/app.o" @libs -o "$out/verify.exe"
        Assert-BuildSuccess verify
        $extra=@()
        if($Preview){$extra+='--preview'}
        & "$out/verify.exe" $out @extra
        Assert-BuildSuccess tests
    }
    if($Measure){
        & $cxx @flags "$root/Windows/tests/measure-desktop.cpp" "$out/app.o" @libs -ldwmapi -ld3d11 -ldxgi -o "$out/desktop.exe"
        Assert-BuildSuccess desktop
        Push-Location $out
        try{
            if($Full){
                & .\desktop.exe modes-frames.csv --modes | Tee-Object -FilePath modes-desktop.csv
            }else{& .\desktop.exe frames.csv | Tee-Object -FilePath desktop.csv}
            Assert-BuildSuccess desktop
            $choices=if($Full){@('low30','low60','60','120')}else{@('60','120')}
            if($Power){$choices=@()}
            foreach($hz in $choices){
                $process=Start-Process -FilePath $exe -ArgumentList "--benchmark $hz" -WorkingDirectory $out -WindowStyle Hidden -PassThru -Wait
                if($process.ExitCode){throw "Benchmark failed with exit code $($process.ExitCode)"}
                Copy-Item benchmark.txt "benchmark-$hz.txt" -Force
                Get-Content benchmark.txt
            }
        }finally{Pop-Location}
        if($Power){
            $watts=& "$PSScriptRoot/full/measure-power.ps1" -Toolchain $Toolchain -Directory $out -Executable $exe | Tee-Object -FilePath "$out/watts.log"
            & "$PSScriptRoot/full/summarize-modes.ps1" -Directory $out -Power $watts[-1]
        }elseif($Full){& "$PSScriptRoot/full/summarize-modes.ps1" -Directory $out}
        else{& "$PSScriptRoot/summarize.ps1" -Directory $out}
    }
    if($production){
        & "$root/Windows/tests/motion-pack/check.ps1" -Toolchain $Toolchain
        & "$root/Windows/tests/technical/T03/run.ps1" -Toolchain $Toolchain -SwitchOnly
        & "$root/Windows/tests/technical/E03/run.ps1" -Toolchain $Toolchain
        try{
            foreach($package in $packages){[IO.File]::Move("$packageDir/$package","$out/$package")}
        }catch{
            foreach($package in $packages){Remove-PackageFile "$out/$package"}
            throw
        }
        Write-Output 'PASS Windows release tests'
        $packages | ForEach-Object {Get-Item -LiteralPath "$out/$_" | Select-Object FullName,Length}
    }
}finally{
    try{
        if($lock){
            foreach($package in $packages){
                if($packageDir -ne $out){Remove-PackageFile "$packageDir/$package"}
            }
            if($packageDir -ne $out){
                if([IO.Directory]::Exists("$packageDir/v1-upgrade")){[IO.Directory]::Delete("$packageDir/v1-upgrade")}
                [IO.Directory]::Delete($packageDir)
            }
        }
    }finally{
        if($lock){$lock.Dispose()}
        Pop-Location
    }
}
