param([ValidateSet("Debug","Release")]$Config="Release")
$root = Split-Path -Parent $PSScriptRoot
& (Join-Path $PSScriptRoot "vendor.ps1")
New-Item -ItemType Directory -Force -Path (Join-Path $root "build") | Out-Null
cmake -S $root -B (Join-Path $root "build") -A x64
cmake --build (Join-Path $root "build") --config $Config
