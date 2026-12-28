#pragma once
#include "nlohmann/json.hpp"
#include "scanner.hpp"
#include <string>

struct SavedScan {
    int id = 0;
    std::string pc_name;
    std::string profile;
    int score = 0;
    std::string cpu_model;
    int cpu_cores = 0;
    double ram_gb = 0.0;
    std::string gpu_model;
    double disk_total_gb = 0.0;
    double disk_free_gb = 0.0;
    std::string os_version;
    std::string raw_json;
    std::string created_at;
};

class Database {
public:
    explicit Database(const std::string& databasePath);
    ~Database();
    Database(const Database&) = delete;
    Database& operator=(const Database&) = delete;

    SavedScan insertScan(const std::string& profile, int score,
                         const ScanHardware& hardware,
                         const nlohmann::json& rawJson);
    nlohmann::json fetchHistory() const;
    nlohmann::json fetchLeaderboard(const std::string& profile) const;
    nlohmann::json fetchScan(int id) const;

private:
    struct sqlite3* db_ = nullptr;
};
