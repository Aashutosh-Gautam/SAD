#pragma once
#include "nlohmann/json.hpp"
#include "hw_detect.hpp"
#include "scoring.hpp"
#include <string>

class Database {
public:
    explicit Database(const std::string& path);
    ~Database();
    Database(const Database&) = delete;
    Database& operator=(const Database&) = delete;
    void upsert(const HardwareProfile&, const std::string&, const ScoreResult&);
    nlohmann::json leaderboard(const std::string&) const;
    nlohmann::json history(const std::string&, const std::string&) const;

private:
    struct sqlite3* db_ = nullptr;
};
