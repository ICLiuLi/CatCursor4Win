param(
    [string]$Toolchain,
    [switch]$Test,
    [switch]$Measure,
    [switch]$Power,
    [switch]$CompatibilityAsset
)

$ErrorActionPreference = 'Stop'
& "$PSScriptRoot/prototypes/native-devon/build.ps1" -Full @PSBoundParameters
