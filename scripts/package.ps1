#Requires -Version 7.0
[CmdletBinding()]
param([string]$BuildDirectory)
$ErrorActionPreference = 'Stop'
$root = Split-Path $PSScriptRoot
if (!$BuildDirectory) { $BuildDirectory = "$root/build/all/Release" }
$out = Join-Path $BuildDirectory 'release'
New-Item $out -ItemType Directory -Force | Out-Null
foreach ($file in Get-ChildItem "$root/enhancers/*/enhancer.json") {
    $module = Get-Content $file -Raw | ConvertFrom-Json
    $addon = Join-Path "$BuildDirectory/artifacts" $module.artifact
    if (!(Test-Path -LiteralPath $addon -PathType Leaf)) { throw "Missing release artifact $addon" }
    Copy-Item -LiteralPath $addon -Destination $out -Force
    $bundle = Join-Path $BuildDirectory ('notices/' + $file.Directory.Name)
    New-Item $bundle -ItemType Directory -Force | Out-Null
    Copy-Item -LiteralPath "$root/LICENSE" -Destination $bundle -Force
    foreach ($notice in $module.notices) {
        $dest = Join-Path $bundle $notice
        New-Item (Split-Path $dest) -ItemType Directory -Force | Out-Null
        Copy-Item -LiteralPath (Join-Path $root $notice) -Destination (Split-Path $dest) -Recurse -Force
    }
}
Compress-Archive -Path "$BuildDirectory/notices/*" -DestinationPath "$out/Notices.zip" -Force
