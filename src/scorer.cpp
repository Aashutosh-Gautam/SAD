#include "scorer.hpp"
#include <algorithm>
#include <cmath>
#include <sstream>

namespace {
int clampScore(int value) {
    return std::max(0, std::min(100, value));
}

int cpuScore(const ScanHardware& hardware) {
    int score = 20;
    std::string cpu = hardware.cpu_model;
    std::transform(cpu.begin(), cpu.end(), cpu.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    if (cpu.find("i9") != std::string::npos || cpu.find("ryzen 9") != std::string::npos) score = 96;
    else if (cpu.find("i7") != std::string::npos || cpu.find("ryzen 7") != std::string::npos) score = 82;
    else if (cpu.find("i5") != std::string::npos || cpu.find("ryzen 5") != std::string::npos) score = 68;
    else if (cpu.find("i3") != std::string::npos || cpu.find("ryzen 3") != std::string::npos) score = 48;
    else score = 55;
    score = std::max(score, std::min(100, 25 + hardware.cpu_cores * 5));
    return clampScore(score);
}

int ramScore(double ramGb) {
    if (ramGb >= 64.0) return 100;
    if (ramGb >= 32.0) return 92;
    if (ramGb >= 16.0) return 78;
    if (ramGb >= 8.0) return 58;
    if (ramGb >= 4.0) return 38;
    return 20;
}

int gpuScore(const ScanHardware& hardware) {
    std::string gpu = hardware.gpu_model;
    std::transform(gpu.begin(), gpu.end(), gpu.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    if (gpu.find("4090") != std::string::npos || gpu.find("7900 xtx") != std::string::npos) return 100;
    if (gpu.find("4080") != std::string::npos || gpu.find("4070") != std::string::npos ||
        gpu.find("7800") != std::string::npos) return 88;
    if (gpu.find("3060") != std::string::npos || gpu.find("3070") != std::string::npos ||
        gpu.find("6700") != std::string::npos) return 74;
    if (gpu.find("1650") != std::string::npos || gpu.find("6600") != std::string::npos) return 58;
    if (gpu.find("integrated") != std::string::npos ||
        gpu.find("uhd") != std::string::npos ||
        gpu.find("radeon(tm)") != std::string::npos ||
        gpu.find("radeon graphics") != std::string::npos) return 42;
    if (hardware.gpu_vram_gb >= 12.0) return 82;
    if (hardware.gpu_vram_gb >= 8.0) return 70;
    if (hardware.gpu_vram_gb >= 4.0) return 55;
    return 38;
}

int storageScore(const ScanHardware& hardware) {
    int score = 45;
    if (hardware.disk_free_gb >= 100.0) score += 25;
    else if (hardware.disk_free_gb >= 50.0) score += 18;
    else if (hardware.disk_free_gb >= 20.0) score += 8;
    if (hardware.disk_total_gb >= 1000.0) score += 15;
    else if (hardware.disk_total_gb >= 500.0) score += 10;
    else if (hardware.disk_total_gb >= 250.0) score += 5;
    return clampScore(score);
}
}

ScoreBreakdown calculateScore(const ScanHardware& hardware, const std::string& profile) {
    ScoreBreakdown breakdown;
    breakdown.cpu = cpuScore(hardware);
    breakdown.ram = ramScore(hardware.ram_gb);
    breakdown.gpu = gpuScore(hardware);
    breakdown.storage = storageScore(hardware);

    double weighted = 0.0;
    if (profile == "Gaming") {
        weighted = breakdown.gpu * 0.45 + breakdown.cpu * 0.30 +
                   breakdown.ram * 0.15 + breakdown.storage * 0.10;
    } else if (profile == "Creator") {
        weighted = breakdown.cpu * 0.35 + breakdown.ram * 0.25 +
                   breakdown.gpu * 0.25 + breakdown.storage * 0.15;
    } else if (profile == "Office / Student") {
        weighted = breakdown.ram * 0.35 + breakdown.storage * 0.30 +
                   breakdown.cpu * 0.25 + breakdown.gpu * 0.10;
    } else {
        weighted = (breakdown.cpu + breakdown.ram + breakdown.gpu + breakdown.storage) / 4.0;
    }
    breakdown.score = clampScore(static_cast<int>(std::round(weighted)));
    return breakdown;
}

nlohmann::json hardwareToJson(const ScanHardware& hardware, const std::string& profile,
                              const ScoreBreakdown& breakdown) {
    nlohmann::json result;
    result["profile"] = profile;
    result["score"] = breakdown.score;
    result["pc_name"] = hardware.pc_name;
    result["cpu_model"] = hardware.cpu_model;
    result["cpu_cores"] = hardware.cpu_cores;
    result["cpu_threads"] = hardware.cpu_threads;
    result["ram_gb"] = hardware.ram_gb;
    result["ram_available_gb"] = hardware.ram_available_gb;
    result["gpu_model"] = hardware.gpu_model;
    result["gpu_vram_gb"] = hardware.gpu_vram_gb;
    result["disk_total_gb"] = hardware.disk_total_gb;
    result["disk_free_gb"] = hardware.disk_free_gb;
    result["os_version"] = hardware.os_version;
    result["scores"] = {
        {"cpu", breakdown.cpu},
        {"ram", breakdown.ram},
        {"gpu", breakdown.gpu},
        {"storage", breakdown.storage}
    };
    return result;
}
