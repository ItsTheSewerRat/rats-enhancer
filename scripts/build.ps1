#Requires -Version 7.0
[CmdletBinding()]
param(
    [ValidatePattern('^[a-z0-9-]+$')][string]$Game = 'all',
    [ValidateSet('Release','Debug')][string]$Configuration = 'Release',
    [switch]$Test
)
$ErrorActionPreference = 'Stop'
$root = Split-Path $PSScriptRoot
$manifests = @(Get-ChildItem "$root/enhancers/*/enhancer.json" |
    Where-Object { $Game -eq 'all' -or $_.Directory.Name -ceq $Game })
if (!$manifests.Count) { throw "Unknown enhancer '$Game'." }

# Fetch only the SDK directories used by these targets. Streamline's headers are plain Git files.
$dependencies = @($manifests | ForEach-Object {
    (Get-Content $_ -Raw | ConvertFrom-Json).dependencies
} | Sort-Object -Unique)
$modules = @($dependencies | ForEach-Object { 'third_party/' + $_.Split('/')[0] } | Sort-Object -Unique)
$previousSmudge = $env:GIT_LFS_SKIP_SMUDGE
try {
    $env:GIT_LFS_SKIP_SMUDGE = '1'
    if ($modules.Count) {
        git -C $root submodule update --init --depth 1 --jobs 4 -- @modules
        if ($LASTEXITCODE) { throw 'SDK checkout failed.' }
    }
    foreach ($module in $modules) {
        $prefix = (Split-Path $module -Leaf) + '/'
        $children = @($dependencies | Where-Object { $_.StartsWith($prefix) } |
            ForEach-Object { $_.Substring($prefix.Length) })
        if ($children.Count) {
            git -C "$root/$module" submodule update --init --depth 1 --jobs 4 -- @children
            if ($LASTEXITCODE) { throw "SDK checkout failed for $module." }
        }
    }
} finally { $env:GIT_LFS_SKIP_SMUDGE = $previousSmudge }

$vswhere = "${env:ProgramFiles(x86)}/Microsoft Visual Studio/Installer/vswhere.exe"
$vs = & $vswhere -latest -products '*' -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
if (!$vs) { throw 'Install Visual Studio C++ Build Tools and a Windows SDK.' }
& "$vs/Common7/Tools/Launch-VsDevShell.ps1" -Arch amd64 -HostArch amd64 -SkipAutomaticLocation | Out-Null
if (!(Get-Command clang-cl -ErrorAction SilentlyContinue)) {
    $env:PATH = "$vs/VC/Tools/Llvm/x64/bin;${env:ProgramFiles}/LLVM/bin;$env:PATH"
}
$build = "$root/build/$Game/$Configuration"
$testValue = if ($Test) { 'ON' } else { 'OFF' }
$options = @("-DBUILD_TESTING=$testValue")
if ($manifests.Directory.Name -contains 'endfield') { $options += "-DRATS_ENDFIELD_BUILD_TESTS=$testValue" }
cmake -S $root -B $build -G Ninja "-DRATS_GAME=$Game" "-DCMAKE_BUILD_TYPE=$Configuration" -DCMAKE_C_COMPILER=clang-cl -DCMAKE_CXX_COMPILER=clang-cl @options
if ($LASTEXITCODE) { throw 'CMake configuration failed.' }
cmake --build $build --parallel 4
if ($LASTEXITCODE) { throw 'Build failed.' }
if ($Test) {
    ctest --test-dir $build --output-on-failure
    if ($LASTEXITCODE) { throw 'Tests failed.' }
}
foreach ($manifest in $manifests) {
    $name = (Get-Content $manifest -Raw | ConvertFrom-Json).artifact
    if (!(Test-Path -LiteralPath "$build/artifacts/$name" -PathType Leaf)) { throw "Missing $name" }
}
