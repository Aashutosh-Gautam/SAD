cmake_minimum_required(VERSION 3.20)
project(PCHardwareProfiler VERSION 1.0 LANGUAGES CXX C)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

set(SRC_DIR ${CMAKE_CURRENT_SOURCE_DIR}/src)
set(THIRD_PARTY ${CMAKE_CURRENT_SOURCE_DIR}/third_party)

add_executable(PCHardwareProfiler
    ${SRC_DIR}/main.cpp
    ${SRC_DIR}/hw_detect.cpp
    ${SRC_DIR}/scoring.cpp
    ${SRC_DIR}/db.cpp
    ${THIRD_PARTY}/sqlite3.c
    app.manifest
)

target_include_directories(PCHardwareProfiler PRIVATE ${SRC_DIR} ${THIRD_PARTY})
target_compile_definitions(PCHardwareProfiler PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX)

if(MSVC)
    target_compile_options(PCHardwareProfiler PRIVATE /W4 /permissive-)
    target_link_options(PCHardwareProfiler PRIVATE "/MANIFESTUAC:level='requireAdministrator' uiAccess='false'")
else()
    target_compile_options(PCHardwareProfiler PRIVATE -Wall -Wextra -Wpedantic)
endif()

target_link_libraries(PCHardwareProfiler PRIVATE wbemuuid ole32 oleaut32 dxgi d3d11 setupapi winhttp advapi32 crypt32)

if(MSVC)
    set_property(TARGET PCHardwareProfiler PROPERTY VS_DPI_AWARE_PER_MONITOR_HIGH)
endif()
