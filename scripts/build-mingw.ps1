$root = Split-Path -Parent $PSScriptRoot
& (Join-Path $PSScriptRoot "vendor.ps1")
New-Item -ItemType Directory -Force -Path (Join-Path $root "build-mingw") | Out-Null
cmake -S $root -B (Join-Path $root "build-mingw") -G "MinGW Makefiles" -DCMAKE_BUILD_TYPE=Release
cmake --build (Join-Path $root "build-mingw")
