param([switch]$ChartOnly)
$ErrorActionPreference = "Stop"
$root = Split-Path -Parent $PSScriptRoot
$thirdParty = Join-Path $root "third_party"
$vendor = Join-Path $root "web/vendor"
New-Item -ItemType Directory -Force -Path $thirdParty,$vendor | Out-Null

function Download-File($Uri, $Out) {
    [Net.ServicePointManager]::SecurityProtocol = [Net.SecurityProtocolType]::Tls12
    Invoke-WebRequest -UseBasicParsing -Uri $Uri -OutFile $Out
}

if (-not $ChartOnly) {
    Download-File "https://raw.githubusercontent.com/yhirose/cpp-httplib/v0.18.3/httplib.h" (Join-Path $thirdParty "httplib.h")
    Download-File "https://raw.githubusercontent.com/nlohmann/json/v3.11.3/single_include/nlohmann/json.hpp" (Join-Path $thirdParty "json.hpp")
    Download-File "https://www.sqlite.org/2024/sqlite-amalgamation-3450200.zip" (Join-Path $thirdParty "sqlite.zip")
    Expand-Archive -Force (Join-Path $thirdParty "sqlite.zip") (Join-Path $thirdParty "_sqlite")
    Copy-Item (Join-Path $thirdParty "_sqlite/sqlite-amalgamation-3450200/sqlite3.c") (Join-Path $thirdParty "sqlite3.c")
    Copy-Item (Join-Path $thirdParty "_sqlite/sqlite-amalgamation-3450200/sqlite3.h") (Join-Path $thirdParty "sqlite3.h")
    Remove-Item -Recurse -Force (Join-Path $thirdParty "_sqlite"), (Join-Path $thirdParty "sqlite.zip")
}

Download-File "https://cdn.jsdelivr.net/npm/chart.js@4.4.7/dist/chart.umd.min.js" (Join-Path $vendor "chart.umd.min.js")
Write-Host "Pinned dependency vendor step complete." -ForegroundColor Green
