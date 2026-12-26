$ErrorActionPreference = 'Stop'
$root = Split-Path $PSScriptRoot
$publish = Join-Path $root 'dist/native'
$zip = Join-Path $root 'dist/CatCursor-Windows-x64.zip'
& "$PSScriptRoot/native/build.cmd"
if ($LASTEXITCODE -ne 0) { throw 'Native build failed' }
# The updater reads CatCursor.exe directly from the first ZIP entry.
Compress-Archive -LiteralPath "$publish/CatCursor.exe","$root/LICENSE","$PSScriptRoot/native/README.md","$PSScriptRoot/native/third_party/THIRD-PARTY-NOTICES.txt" -DestinationPath $zip -Force
Get-FileHash -LiteralPath $zip -Algorithm SHA256
