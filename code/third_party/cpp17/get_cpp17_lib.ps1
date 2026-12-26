#Requires -Version 5.1
$ErrorActionPreference = 'Stop'

$sdkRoot = [IO.Path]::GetFullPath((Join-Path $PSScriptRoot '../../..'))
if ([IO.Path]::DirectorySeparatorChar -eq '\') {
    $cmakeDir = Join-Path $sdkRoot 'tools/cmake/windows'
    $cmakeName = 'cmake.exe'
} else {
    $cmakeDir = Join-Path $sdkRoot 'tools/cmake/linux'
    $cmakeName = 'cmake'
}

# Prefer the CMake already installed by IMDE.
$cmake = $null
if (Test-Path -LiteralPath $cmakeDir -PathType Container) {
    $cmake = Get-ChildItem -LiteralPath $cmakeDir -Recurse -File -Filter $cmakeName |
        Sort-Object FullName | Select-Object -First 1 -ExpandProperty FullName
}
if (-not $cmake) {
    $command = Get-Command $cmakeName -CommandType Application -ErrorAction SilentlyContinue |
        Select-Object -First 1
    if (-not $command) {
        throw 'CMake 3.20 or newer is required. Install it or run imde doctor to set up SDK tools.'
    }
    $cmake = $command.Path
}

& $cmake -P (Join-Path $PSScriptRoot 'get_cpp17_lib.cmake')
exit $LASTEXITCODE
