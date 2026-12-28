#pragma once
#include <cstdint>
#include <string>
#include <vector>

struct HardwareProfile {
    std::string pc_name;
    std::string hardware_uuid;
    std::string spec_hash;
    std::string cpu_name = "Unknown CPU";
    int cpu_threads = 1;
    int cpu_cores = 1;
    std::string gpu_name = "Unknown GPU";
    uint64_t gpu_vram_mb = 0;
    uint64_t ram_total_mb = 0;
    int ram_dimm_count = 0;
    std::string ram_type = "Unknown";
    std::string ram_summary;
    std::vector<std::string> storage_devices;
    std::string storage_summary = "Unknown";
};

HardwareProfile detectHardware();
