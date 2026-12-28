cmake_minimum_required(VERSION 3.20)
project(PCHardwareProfiler LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

add_executable(PCHardwareProfiler
    src/main.cpp
    src/scanner.cpp
    src/db.cpp
    src/scorer.cpp
    third_party/sqlite3.c
    app.manifest
)

target_include_directories(PCHardwareProfiler PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/src
    ${CMAKE_CURRENT_SOURCE_DIR}/third_party
)

target_compile_definitions(PCHardwareProfiler PRIVATE
    WIN32_LEAN_AND_MEAN
    NOMINMAX
)

if(MSVC)
    target_compile_options(PCHardwareProfiler PRIVATE /W4 /permissive- /utf-8)
    target_link_options(PCHardwareProfiler PRIVATE "/MANIFESTUAC:level='requireAdministrator' uiAccess='false'")
else()
    target_compile_options(PCHardwareProfiler PRIVATE -Wall -Wextra -Wpedantic)
endif()

target_link_libraries(PCHardwareProfiler PRIVATE
    wbemuuid ole32 oleaut32 dxgi d3d11 setupapi winhttp
    ws2_32 iphlpapi advapi32 crypt32 shell32 version
)
