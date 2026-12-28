# SAD - Windows PC Hardware Profiler

SAD is a fully local Windows 10/11 x64 hardware scanner and performance dashboard.
It runs only on `127.0.0.1:8765`, stores scans in `data/profiler.db`, and requires no
third-party runtime installation.

## Build in GitHub Actions

Push to `main` or run the workflow manually. The `SAD-Portable` artifact contains
`PCHardwareProfiler.exe`, `web/`, and `data/`.

## Local build

An existing Visual Studio 2022 x64 toolchain is required only to build:

```powershell
cmake -S . -B build -G "Visual Studio 17 2022" -A x64
cmake --build build --config Release
```

The executable package can be created in GitHub Actions or with:

```powershell
New-Item -ItemType Directory -Force dist/SAD-Portable
Copy-Item build/Release/PCHardwareProfiler.exe dist/SAD-Portable/
Copy-Item web dist/SAD-Portable/web -Recurse -Force
Copy-Item data dist/SAD-Portable/data -Recurse -Force
Compress-Archive -Path dist/SAD-Portable/* -DestinationPath SAD-Portable.zip -Force
```

The build uses the static MSVC C/C++ runtime setting:
`CMAKE_MSVC_RUNTIME_LIBRARY="MultiThreaded$<$<CONFIG:Debug>:Debug>"`.
