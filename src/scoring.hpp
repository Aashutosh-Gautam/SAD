#pragma once
#include "hw_detect.hpp"
#include "nlohmann/json.hpp"
#include <string>

struct ScoreResult {
    double cpu_score = 0;
    double gpu_score = 0;
    double ram_score = 0;
    double storage_score = 0;
    double overall_score = 0;
};

nlohmann::json loadScores();
ScoreResult calculateScores(const HardwareProfile&, const std::string&, const nlohmann::json&);
nlohmann::json evaluateProfile(const HardwareProfile&, const ScoreResult&, const std::string&, const nlohmann::json&);
