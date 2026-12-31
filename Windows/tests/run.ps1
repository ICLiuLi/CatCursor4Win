param(
    [switch]$UseExistingBuilds,
    [switch]$SkipBenchmark,
    [switch]$RecordPerformance,
    [switch]$ReleasePerformance,
    [string]$PerformanceVersion,
    [string]$BuildDirectory,
    [string]$ReleaseDirectory,
    [string]$LlvmBin,
    [string]$Python = 'python.exe'
)

$ErrorActionPreference = 'Stop'
if ($SkipBenchmark -and $RecordPerformance) { throw 'Cannot record performance with -SkipBenchmark.' }
if ($ReleasePerformance -and !$RecordPerformance) { throw '-ReleasePerformance requires -RecordPerformance.' }
$windows = Split-Path $PSScriptRoot -Parent
$root = Split-Path $windows -Parent
$native = Join-Path $windows 'native'
$dist = Join-Path $root 'dist'
$bin = Join-Path $dist 'test-bin'
$reports = Join-Path $dist 'test-results'
New-Item -Path $bin,$reports -ItemType Directory -Force | Out-Null
if (!$BuildDirectory) { $BuildDirectory = $dist }
$BuildDirectory = [IO.Path]::GetFullPath($BuildDirectory)

if (!$UseExistingBuilds) {
    if ($LlvmBin) { throw 'Supply existing LLVM builds with -UseExistingBuilds.' }
    & (Join-Path $windows 'build-legacy.ps1') -Package Both
    & (Join-Path $windows 'build-legacy.ps1') -Package Both -Meowse -ReuseFrames
    $ReleaseDirectory = $dist
}

if (!$LlvmBin -and !(Get-Command cl.exe -ErrorAction SilentlyContinue)) {
    $vswhere = Join-Path ([Environment]::GetEnvironmentVariable('ProgramFiles(x86)')) 'Microsoft Visual Studio/Installer/vswhere.exe'
    $visualStudio = & $vswhere -latest -products '*' -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
    if (!$visualStudio) { throw 'Visual Studio desktop C++ tools are required.' }
    Import-Module (Join-Path $visualStudio 'Common7/Tools/Microsoft.VisualStudio.DevShell.dll')
    Enter-VsDevShell -VsInstallPath $visualStudio -SkipAutomaticLocation -DevCmdArguments '-arch=x64 -host_arch=x64' | Out-Null
}

function Invoke-NativeTestTool([string]$Program, [string[]]$Arguments) {
    & $Program @Arguments
    if ($LASTEXITCODE -ne 0) { throw "$Program returned $LASTEXITCODE" }
}

function Get-EditionBuild([string]$Edition, [string]$ReleaseName) {
    $standard = Join-Path $BuildDirectory $ReleaseName
    if (Test-Path -LiteralPath $standard -PathType Container) { return $standard }
    return Join-Path $BuildDirectory $Edition
}

function Build-TestExecutable([string]$Source, [string]$Output, [string]$Includes,
                              [string[]]$Definitions, [string[]]$Objects, [string[]]$Libraries,
                              [switch]$Gui) {
    $sourceFile = Join-Path $PSScriptRoot $Source
    if ($LlvmBin) {
        $compiler = Join-Path $LlvmBin 'x86_64-w64-mingw32-clang++.exe'
        $flags = @('-O2','-std=c++17','-DUNICODE','-D_UNICODE','-D_WIN32_WINNT=0x0A00',
                   '-DWINVER=0x0A00','-fms-extensions','-static',"-I$native","-I$Includes")
        if ($Gui -or $Source -ne 'verify-runtime.cpp') { $flags += '-municode' }
        if ($Gui) { $flags += '-mwindows' }
        $flags += @($Definitions | ForEach-Object { "-D$_" })
        $links = @($Libraries | ForEach-Object { "-l$_" })
        Invoke-NativeTestTool $compiler ($flags + @($sourceFile) + $Objects + $links + @('-o',$Output))
    } else {
        $flags = @('/nologo','/O2','/std:c++17','/utf-8','/EHsc','/MT','/DUNICODE','/D_UNICODE',
                   '/D_WIN32_WINNT=0x0A00',"/I$native","/I$Includes","/Fe$Output","/Fo$Output.obj")
        $flags += @($Definitions | ForEach-Object { "/D$_" })
        $links = @($Libraries | ForEach-Object { "$_.lib" })
        $subsystem = if ($Gui) { '/SUBSYSTEM:WINDOWS' } else { '/SUBSYSTEM:CONSOLE' }
        Invoke-NativeTestTool 'cl.exe' ($flags + @($sourceFile) + $Objects + $links + @('/link',$subsystem,'/MANIFEST:NO'))
    }
}

$base = Get-EditionBuild 'base' 'native'
$full = Get-EditionBuild 'full' 'native-full'
$tiny = if ($LlvmBin) { 'miniz_tinfl.o' } else { 'miniz_tinfl.obj' }
$libraries = @('user32','gdi32','shell32','ole32','windowscodecs','shcore','uuid','winhttp','bcrypt','version','comctl32','wtsapi32')
foreach ($edition in @(@{Path=$base; Define=@()},@{Path=$full; Define=@('CATCURSOR_FULL=1')})) {
    $path = $edition.Path
    foreach ($exe in 'CatCursor.exe','Meowse.exe') {
        if (!(Test-Path -LiteralPath (Join-Path $path $exe))) { throw "Missing test build $path/$exe" }
    }
    $resource = if ($LlvmBin) { 'CatCursor.o' } else { 'app.res' }
    $objects = @((Join-Path $path $resource),(Join-Path $path $tiny))
    Build-TestExecutable 'verify-runtime.cpp' (Join-Path $path 'verify-runtime.exe') $path $edition.Define $objects $libraries
}
Build-TestExecutable 'verify-updates.cpp' (Join-Path $bin 'verify-updates.exe') $native @() @((Join-Path $base $tiny)) @('bcrypt','winhttp','version')
Build-TestExecutable 'fixture-installer.cpp' (Join-Path $bin 'fixture-installer.exe') $native @() @() @('user32','shell32','version') -Gui

foreach ($brand in 'legacy','meowse') {
    $fixtureSource = Join-Path $PSScriptRoot 'fixture.rc'
    $fixtureObject = Join-Path $bin "$brand.res"
    if ($LlvmBin) {
        $fixtureObject = Join-Path $bin "$brand.o"
        $flags = @('-i',$fixtureSource,'-O','coff','-o',$fixtureObject)
        if ($brand -eq 'meowse') { $flags += '--define=MEOWSE_FIXTURE' }
        Invoke-NativeTestTool (Join-Path $LlvmBin 'x86_64-w64-mingw32-windres.exe') $flags
    } else {
        $flags = @('/nologo',"/fo$fixtureObject")
        if ($brand -eq 'meowse') { $flags += @('/d','MEOWSE_FIXTURE') }
        Invoke-NativeTestTool 'rc.exe' ($flags + @($fixtureSource))
    }
    Build-TestExecutable 'fixture-process.cpp' (Join-Path $bin "$brand-fixture.exe") $native @() @($fixtureObject) @('user32')
}

$arguments = @('-B',(Join-Path $PSScriptRoot 'run.py'),'--binaries',$bin,'--base',$base,'--full',$full,'--reports',$reports)
Invoke-NativeTestTool $Python @('-B',(Join-Path $PSScriptRoot 'test_performance_report.py'))
if ($SkipBenchmark) { $arguments += '--skip-benchmark' }
else {
    $baseVersion = (Get-Item -LiteralPath (Join-Path $base 'CatCursor.exe')).VersionInfo.FileVersion
    $fullVersion = (Get-Item -LiteralPath (Join-Path $full 'CatCursor.exe')).VersionInfo.FileVersion
    if (!$baseVersion -or $baseVersion -ne $fullVersion) { throw 'Performance builds must have the same file version.' }
    $toolchain = if ($LlvmBin) { 'LLVM-MinGW' } else { 'MSVC' }
    $arguments += @('--build-version',$baseVersion,'--toolchain',$toolchain)
    if ($PerformanceVersion) { $arguments += @('--performance-version',$PerformanceVersion) }
    if ($RecordPerformance) { $arguments += '--record-performance' }
    if ($ReleasePerformance) { $arguments += '--release-performance' }
}
if ($ReleaseDirectory) { $arguments += @('--release-dir',$ReleaseDirectory) }
Invoke-NativeTestTool $Python $arguments
