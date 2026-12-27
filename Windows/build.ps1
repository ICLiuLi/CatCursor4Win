param(
    [ValidateSet('Base','Full','Both')]
    [string]$Package = 'Base'
)

$ErrorActionPreference = 'Stop'
$root = Split-Path $PSScriptRoot
$editions = if ($Package -eq 'Both') { 'Base','Full' } else { $Package }
foreach ($edition in $editions) {
    $suffix = if ($edition -eq 'Full') { '-Full' } else { '' }
    $publish = Join-Path $root "dist/native$suffix"
    $zip = Join-Path $root "dist/CatCursor-Windows-x64$suffix.zip"
    & "$PSScriptRoot/native/build.cmd" bake $edition
    if ($LASTEXITCODE -ne 0) { throw "Native build failed for $edition" }
    # The updater reads CatCursor.exe directly from the first ZIP entry.
    Compress-Archive -LiteralPath "$publish/CatCursor.exe","$root/LICENSE","$PSScriptRoot/native/README.md","$PSScriptRoot/native/third_party/THIRD-PARTY-NOTICES.txt" -DestinationPath $zip -Force
    Get-FileHash -LiteralPath $zip -Algorithm SHA256
}
