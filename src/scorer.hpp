#pragma once
#include "scanner.hpp"
#include "nlohmann/json.hpp"
#include <string>

struct ScoreBreakdown {
    int score = 0;
    int cpu = 0;
    int ram = 0;
    int gpu = 0;
    int storage = 0;
};

ScoreBreakdown calculateScore(const ScanHardware& hardware, const std::string& profile);
nlohmann::json hardwareToJson(const ScanHardware& hardware, const std::string& profile,
                              const ScoreBreakdown& breakdown);
