param(
    [ValidateSet('Base','Full','Both')]
    [string]$Package = 'Base',
    [switch]$Meowse,
    [switch]$ReuseFrames
)

$ErrorActionPreference = 'Stop'
$root = Split-Path $PSScriptRoot
$editions = if ($Package -eq 'Both') { 'Base','Full' } else { $Package }
$name = if ($Meowse) { 'Meowse' } else { 'CatCursor' }
$guide = Join-Path $PSScriptRoot 'native/README.md'
foreach ($edition in $editions) {
    $suffix = if ($edition -eq 'Full') { '-Full' } else { '' }
    $publish = Join-Path $root "dist/native$suffix"
    $zip = Join-Path $root "dist/$name-Windows-x64$suffix.zip"
    $buildMode = if ($ReuseFrames) { 'quick' } else { 'bake' }
    & "$PSScriptRoot/native/build.cmd" $buildMode $edition $name
    if ($LASTEXITCODE -ne 0) { throw "Native build failed for $edition" }
    $packagedGuide = $guide
    if ($Meowse) {
        $packagedGuide = Join-Path $publish 'README.md'
        $content = [IO.File]::ReadAllText($guide).Replace('CatCursor.exe', 'Meowse.exe')
        [IO.File]::WriteAllText($packagedGuide, $content)
    }
    # The updater reads the executable directly from the first ZIP entry.
    Compress-Archive -LiteralPath "$publish/$name.exe","$root/LICENSE",$packagedGuide,"$PSScriptRoot/native/third_party/THIRD-PARTY-NOTICES.txt" -DestinationPath $zip -Force
    Get-FileHash -LiteralPath $zip -Algorithm SHA256
}
