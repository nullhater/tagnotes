param(
    [ValidateSet('Debug', 'Release')]
    [string] $Configuration = 'Release',
    [switch] $Test
)

$ErrorActionPreference = 'Stop'
$repo = (Resolve-Path (Join-Path $PSScriptRoot '../..')).Path
$cmake = (Get-Command cmake.exe -ErrorAction SilentlyContinue).Source
if (!$cmake) {
    $vswhere = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio/Installer/vswhere.exe'
    if (Test-Path -LiteralPath $vswhere) {
        $cmake = & $vswhere -latest -products '*' -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -find 'Common7/IDE/CommonExtensions/Microsoft/CMake/CMake/bin/cmake.exe' | Select-Object -First 1
    }
}
if (!$cmake) { throw 'Install CMake and the Desktop development with C++ workload for Visual Studio.' }

Push-Location $repo
try {
    & (Join-Path $repo 'gradlew.bat') --project-dir $PSScriptRoot "link${Configuration}SharedMingwX64" --console=plain
    if ($LASTEXITCODE -ne 0) { throw 'Kotlin/Native build failed.' }

    $bridge = Join-Path $PSScriptRoot "build/bin/mingwX64/$($Configuration.ToLowerInvariant())Shared"
    $build = Join-Path $PSScriptRoot "build/$Configuration"
    & $cmake -S $PSScriptRoot -B $build -A x64 "-DTAGNOTES_CORE_DIR=$bridge"
    if ($LASTEXITCODE -ne 0) { throw 'CMake configuration failed.' }

    & $cmake --build $build --config $Configuration
    if ($LASTEXITCODE -ne 0) { throw 'Windows adapter build failed.' }

    if ($Test) {
        $ctest = Join-Path (Split-Path -Parent $cmake) 'ctest.exe'
        & $ctest --test-dir $build -C $Configuration --output-on-failure
        if ($LASTEXITCODE -ne 0) { throw 'Windows adapter tests failed.' }
    }
    Write-Output (Join-Path $build 'bin/Tagnotes.exe')
} finally {
    Pop-Location
}
