#Requires -Version 7.0
[CmdletBinding()]
param([string]$BuildDirectory)
$ErrorActionPreference = 'Stop'
$root = Split-Path $PSScriptRoot
if (!$BuildDirectory) { $BuildDirectory = "$root/build" }

$manifests = @(Get-ChildItem "$root/enhancers/*/enhancer.json")
$cache = Join-Path $BuildDirectory 'CMakeCache.txt'
if (Test-Path -LiteralPath $cache) {
    $selection = Select-String -LiteralPath $cache -Pattern '^RATS_GAME:STRING=(.+)$'
    if ($selection -and $selection.Matches[0].Groups[1].Value -ne 'all') {
        $gameName = $selection.Matches[0].Groups[1].Value
        $manifests = @($manifests | Where-Object { $_.Directory.Name -ceq $gameName })
        if (!$manifests) { throw "Unknown configured enhancer '$gameName'." }
    }
}
foreach ($manifest in $manifests) {
    $game = $manifest.Directory.Name
    $info = Get-Content $manifest -Raw | ConvertFrom-Json
    $name = "$game-enhancer.addon64"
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
    Move-Item -Force -LiteralPath $temp.FullName -Destination "$out/$game-enhancer-notices.zip"
}
