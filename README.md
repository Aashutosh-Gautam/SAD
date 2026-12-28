# PC Pulse - Windows PC Hardware Profiler

A local Windows 10/11 x64 hardware profiler, bottleneck analyzer, upgrade advisor, and multi-PC leaderboard prototype.

## Features
- Administrator manifest and startup elevation warning
- PC name, stable hardware UUID, CPU, DXGI GPU/VRAM, RAM/DIMM summary, and storage media detection
- Four scoring profiles: Office / Student, Gaming, Creator, and Balanced
- Bottleneck cards and Good / Better / Best NPR upgrade tiers
- SQLite leaderboard with hardware-change revision history
- Local animated dashboard at `127.0.0.1:8765`
- Remote score-table fetch with silent bundled fallback

## Prerequisites
- Windows 10/11 x64
- Visual Studio 2022 Build Tools or MinGW-w64
- CMake 3.20+
- PowerShell 5.1+
- Internet access for the one-time dependency vendor script

## Vendor dependencies
Run:

```powershell
Set-ExecutionPolicy -Scope Process Bypass
powershell -ExecutionPolicy Bypass -File .\scripts\vendor.ps1
```

Pinned dependencies:
- cpp-httplib v0.18.3
- nlohmann/json v3.11.3
- SQLite amalgamation 3.45.2
- Chart.js 4.4.7

## Build with MSVC
Open an Administrator `x64 Native Tools Command Prompt`, then:

```powershell
powershell -ExecutionPolicy Bypass -File .\scripts\build-msvc.ps1 -Config Release
.\build\Release\PCHardwareProfiler.exe
```

The executable requests Administrator privileges through `app.manifest` and also by MSVC linker manifest policy.

## Build with MinGW-w64
```powershell
powershell -ExecutionPolicy Bypass -File .\scripts\build-mingw.ps1
.\build-mingw\PCHardwareProfiler.exe
```

## Optional remote score API
Set an environment variable before starting the executable:

```powershell
$env:HWP_SCORE_API = "https://your-host.example/scores.json"
.\build\Release\PCHardwareProfiler.exe
```

The response must contain `profiles` and is validated for JSON shape. A timeout or error silently uses `data/scores_fallback.json`. The app binds only to `127.0.0.1:8765`.

## Smoke test
1. Start the executable as Administrator.
2. Open `http://127.0.0.1:8765`.
3. Confirm the health dot reports `Admin active`.
4. Select a profile and press **Rescan PC**.
5. Verify component scores, bottlenecks, and upgrade cards appear.
6. Open the **Leaderboard** view and confirm the PC is ranked.
7. Change hardware, rescan, and open **View** history to confirm revision diff/archiving.

## API
- `GET /api/health`
- `GET /api/scores?profile=balanced`
- `POST /api/scan` with `{"profile":"gaming"}`
- `GET /api/leaderboard?profile=gaming`
- `GET /api/history?uuid=<id>&profile=<p>`

## Stubbed / prototype boundaries
- Network score API has no official hosted endpoint; set `HWP_SCORE_API` to supply one.
- Affiliate URLs in `data/scores_fallback.json` are explicitly marked prototype sample links.
- RAM type and channel data may be unavailable depending on SMBIOS/WMI exposure.
- Storage uses WMI model/media metadata; MSFT_PhysicalDisk is not a hard dependency.
- `winhttp.lib` performs the remote-first request and silently falls back on timeout/error.
