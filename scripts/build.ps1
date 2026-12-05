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
    cmake --preset clang-x64 "-DBUILD_TESTING=$testing"
    if ($LASTEXITCODE) { throw 'CMake configuration failed.' }
    $targets = @()
    if ($Game -ne 'all') {
        if (!(Test-Path "enhancers/$Game/enhancer.json")) { throw "Unknown game '$Game'." }
        $targets = @('--target', $Game)
    }
    # The test executables are built by the default target.
    if ($Test) { $targets = @() }
    cmake --build --preset $preset @targets
    if ($LASTEXITCODE) { throw 'Build failed.' }
    if ($Test) {
        $filter = if ($Game -ne 'all') { @('-R', "^$Game-") } else { @() }
        ctest --test-dir build -C $Configuration --output-on-failure @filter
        if ($LASTEXITCODE) { throw 'Tests failed.' }
    }
} finally { Pop-Location }
