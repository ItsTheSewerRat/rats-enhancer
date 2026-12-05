#Requires -Version 7.0
[CmdletBinding()]
param([string]$BuildDirectory)
$ErrorActionPreference = 'Stop'
$root = Split-Path $PSScriptRoot
if (!$BuildDirectory) { $BuildDirectory = "$root/build" }

foreach ($manifest in Get-ChildItem "$root/enhancers/*/enhancer.json") {
    $game = $manifest.Directory.Name
    $info = Get-Content $manifest -Raw | ConvertFrom-Json
    $name = "rats-enhancer-$game.addon64"
    $addon = Get-Item -LiteralPath "$BuildDirectory/Release/$name"
    if ($addon.VersionInfo.ProductVersion -cne $info.version -or $addon.VersionInfo.OriginalFilename -cne $name) {
        throw "$name has unexpected Windows version metadata."
    }
    $out = Join-Path $BuildDirectory "packages/$game"
    New-Item $out -ItemType Directory -Force | Out-Null
    Copy-Item $addon.FullName "$out/$name" -Force
    $temp = New-TemporaryFile
    $zip = [IO.Compression.ZipFile]::Open($temp.FullName, [IO.Compression.ZipArchiveMode]::Update)
    try {
        $files = @((Get-Item "$root/LICENSE"))
        foreach ($notice in $info.notices) {
            $item = Get-Item -LiteralPath "$root/$notice"
            if ($item.PSIsContainer) { $files += @(Get-ChildItem $item.FullName -Recurse -File) }
            else { $files += $item }
        }
        foreach ($file in $files | Sort-Object FullName -Unique) {
            $entry = [IO.Path]::GetRelativePath($root, $file.FullName).Replace('\','/')
            [void][IO.Compression.ZipFileExtensions]::CreateEntryFromFile($zip, $file.FullName, $entry)
        }
    } finally { $zip.Dispose() }
    Move-Item -Force -LiteralPath $temp.FullName -Destination "$out/rats-enhancer-$game-notices.zip"
}
