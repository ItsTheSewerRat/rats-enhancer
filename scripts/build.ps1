#Requires -Version 7.0
[CmdletBinding()]
param(
    [ValidatePattern('^[a-z0-9-]+$')][string]$Game = 'all',
    [ValidateSet('Release','Debug')][string]$Configuration = 'Release',
    [switch]$Test
)
$ErrorActionPreference = 'Stop'
$root = Split-Path $PSScriptRoot
$vswhere = "${env:ProgramFiles(x86)}/Microsoft Visual Studio/Installer/vswhere.exe"
$vs = & $vswhere -latest -products '*' -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
if (!$vs) { throw 'Install Visual Studio C++ Build Tools and a Windows SDK.' }
& "$vs/Common7/Tools/Launch-VsDevShell.ps1" -Arch amd64 -HostArch amd64 -SkipAutomaticLocation | Out-Null
if (!(Get-Command clang-cl -ErrorAction SilentlyContinue)) {
    $env:PATH = "$vs/VC/Tools/Llvm/x64/bin;${env:ProgramFiles}/LLVM/bin;$env:PATH"
}
Push-Location $root
try {
    $preset = "clang-x64-" + $Configuration.ToLowerInvariant()
    $testing = if ($Test) { 'ON' } else { 'OFF' }
    cmake --preset clang-x64 "-DRATS_GAME=$Game" "-DBUILD_TESTING=$testing"
    if ($LASTEXITCODE) { throw 'CMake configuration failed.' }
    cmake --build --preset $preset
    if ($LASTEXITCODE) { throw 'Build failed.' }
    if ($Test) {
        ctest --test-dir build -C $Configuration --output-on-failure
        if ($LASTEXITCODE) { throw 'Tests failed.' }
    }
} finally { Pop-Location }
