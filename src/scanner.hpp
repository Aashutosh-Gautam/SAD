#pragma once
#include <string>

struct ScanHardware {
    std::string pc_name;
    std::string cpu_model;
    int cpu_cores = 0;
    int cpu_threads = 0;
    double ram_gb = 0.0;
    double ram_available_gb = 0.0;
    std::string gpu_model;
    double gpu_vram_gb = 0.0;
    double disk_total_gb = 0.0;
    double disk_free_gb = 0.0;
    std::string os_version;
};

ScanHardware scanHardware();
