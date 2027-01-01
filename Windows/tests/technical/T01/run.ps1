param([string]$Output)
$ErrorActionPreference='Stop'
$root=(Resolve-Path "$PSScriptRoot/../../../..").Path
if(!$Output){$Output="$root/dist/technical/T01/$([guid]::NewGuid().ToString('N'))/manifest.json"}
$Output=[IO.Path]::GetFullPath($Output)
[IO.Directory]::CreateDirectory((Split-Path -Parent $Output)) | Out-Null
$env:PYTHONIOENCODING='utf-8'
if(Get-Command py -ErrorAction SilentlyContinue){$manifest=& py -3 "$PSScriptRoot/check.py" $root --self-test}
else{$manifest=& python "$PSScriptRoot/check.py" $root --self-test}
if($LASTEXITCODE){throw "Motion validation failed ($LASTEXITCODE)"}
$manifest | Set-Content -LiteralPath $Output -Encoding utf8NoBOM
Write-Output $Output
