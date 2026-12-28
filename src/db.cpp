#include "db.hpp"
#include "sqlite3.h"
#include <stdexcept>

namespace {
void bindText(sqlite3_stmt* statement, int index, const std::string& value) {
    sqlite3_bind_text(statement, index, value.c_str(), -1, SQLITE_TRANSIENT);
}

nlohmann::json rowToJson(sqlite3_stmt* statement) {
    auto text = [&](int column) -> std::string {
        const unsigned char* value = sqlite3_column_text(statement, column);
        return value ? reinterpret_cast<const char*>(value) : std::string{};
    };
    nlohmann::json raw = nlohmann::json::object();
    std::string rawText = text(10);
    if (!rawText.empty()) {
        try { raw = nlohmann::json::parse(rawText); } catch (...) {}
    }
    return {
        {"id", sqlite3_column_int(statement, 0)},
        {"pc_name", text(1)},
        {"profile", text(2)},
        {"score", sqlite3_column_int(statement, 3)},
        {"cpu_model", text(4)},
        {"cpu_cores", sqlite3_column_int(statement, 5)},
        {"ram_gb", sqlite3_column_double(statement, 6)},
        {"gpu_model", text(7)},
        {"disk_total_gb", sqlite3_column_double(statement, 8)},
        {"disk_free_gb", sqlite3_column_double(statement, 9)},
        {"os_version", raw.value("os_version", text(11))},
        {"raw_json", raw},
        {"created_at", text(12)}
    };
}
}

Database::Database(const std::string& databasePath) {
    if (sqlite3_open(databasePath.c_str(), &db_) != SQLITE_OK) {
        std::string message = db_ ? sqlite3_errmsg(db_) : "Unable to open SQLite database";
        if (db_) sqlite3_close(db_);
        db_ = nullptr;
        throw std::runtime_error(message);
    }

    const char* schema = R"SQL(
CREATE TABLE IF NOT EXISTS scans (
  id INTEGER PRIMARY KEY AUTOINCREMENT,
  pc_name TEXT NOT NULL,
  profile TEXT NOT NULL,
  score INTEGER NOT NULL,
  cpu_model TEXT,
  cpu_cores INTEGER,
  ram_gb REAL,
  gpu_model TEXT,
  disk_total_gb REAL,
  disk_free_gb REAL,
  os_version TEXT,
  raw_json TEXT,
  created_at TEXT DEFAULT (datetime('now', 'localtime'))
);
)SQL";
    char* error = nullptr;
    if (sqlite3_exec(db_, schema, nullptr, nullptr, &error) != SQLITE_OK) {
        std::string message = error ? error : "Unable to initialize SQLite database";
        sqlite3_free(error);
        throw std::runtime_error(message);
    }
}

Database::~Database() {
    if (db_) sqlite3_close(db_);
}

SavedScan Database::insertScan(const std::string& profile, int score,
                               const ScanHardware& hardware,
                               const nlohmann::json& rawJson) {
    sqlite3_stmt* statement = nullptr;
    const char* sql =
        "INSERT INTO scans("
        "pc_name,profile,score,cpu_model,cpu_cores,ram_gb,gpu_model,"
        "disk_total_gb,disk_free_gb,os_version,raw_json"
        ") VALUES(?1,?2,?3,?4,?5,?6,?7,?8,?9,?10,?11)";

    if (sqlite3_prepare_v2(db_, sql, -1, &statement, nullptr) != SQLITE_OK)
        throw std::runtime_error(sqlite3_errmsg(db_));

    bindText(statement, 1, hardware.pc_name);
    bindText(statement, 2, profile);
    sqlite3_bind_int(statement, 3, score);
    bindText(statement, 4, hardware.cpu_model);
    sqlite3_bind_int(statement, 5, hardware.cpu_cores);
    sqlite3_bind_double(statement, 6, hardware.ram_gb);
    bindText(statement, 7, hardware.gpu_model);
    sqlite3_bind_double(statement, 8, hardware.disk_total_gb);
    sqlite3_bind_double(statement, 9, hardware.disk_free_gb);
    bindText(statement, 10, hardware.os_version);
    std::string rawText = rawJson.dump();
    bindText(statement, 11, rawText);

    if (sqlite3_step(statement) != SQLITE_DONE) {
        std::string message = sqlite3_errmsg(db_);
        sqlite3_finalize(statement);
        throw std::runtime_error(message);
    }
    sqlite3_int64 id = sqlite3_last_insert_rowid(db_);
    sqlite3_finalize(statement);

    SavedScan saved;
    saved.id = static_cast<int>(id);
    saved.pc_name = hardware.pc_name;
    saved.profile = profile;
    saved.score = score;
    saved.cpu_model = hardware.cpu_model;
    saved.cpu_cores = hardware.cpu_cores;
    saved.ram_gb = hardware.ram_gb;
    saved.gpu_model = hardware.gpu_model;
    saved.disk_total_gb = hardware.disk_total_gb;
    saved.disk_free_gb = hardware.disk_free_gb;
    saved.os_version = hardware.os_version;
    saved.raw_json = rawText;
    return saved;
}

nlohmann::json Database::fetchHistory() const {
    nlohmann::json result = nlohmann::json::array();
    sqlite3_stmt* statement = nullptr;
    const char* sql =
        "SELECT id,pc_name,profile,score,cpu_model,cpu_cores,ram_gb,gpu_model,"
        "disk_total_gb,disk_free_gb,raw_json,os_version,created_at "
        "FROM scans ORDER BY created_at DESC,id DESC";
    if (sqlite3_prepare_v2(db_, sql, -1, &statement, nullptr) != SQLITE_OK)
        throw std::runtime_error(sqlite3_errmsg(db_));
    while (sqlite3_step(statement) == SQLITE_ROW)
        result.push_back(rowToJson(statement));
    sqlite3_finalize(statement);
    return result;
}

nlohmann::json Database::fetchLeaderboard(const std::string& profile) const {
    nlohmann::json result = nlohmann::json::array();
    sqlite3_stmt* statement = nullptr;
    const char* sql =
        "SELECT id,pc_name,profile,score,cpu_model,cpu_cores,ram_gb,gpu_model,"
        "disk_total_gb,disk_free_gb,raw_json,os_version,created_at "
        "FROM scans "
        "WHERE (?1='' OR profile=?1) "
        "ORDER BY score DESC, created_at DESC";
    if (sqlite3_prepare_v2(db_, sql, -1, &statement, nullptr) != SQLITE_OK)
        throw std::runtime_error(sqlite3_errmsg(db_));
    bindText(statement, 1, profile);
    while (sqlite3_step(statement) == SQLITE_ROW)
        result.push_back(rowToJson(statement));
    sqlite3_finalize(statement);
    return result;
}

nlohmann::json Database::fetchScan(int id) const {
    sqlite3_stmt* statement = nullptr;
    const char* sql =
        "SELECT id,pc_name,profile,score,cpu_model,cpu_cores,ram_gb,gpu_model,"
        "disk_total_gb,disk_free_gb,raw_json,os_version,created_at "
        "FROM scans WHERE id=?1";
    if (sqlite3_prepare_v2(db_, sql, -1, &statement, nullptr) != SQLITE_OK)
        throw std::runtime_error(sqlite3_errmsg(db_));
    sqlite3_bind_int(statement, 1, id);
    nlohmann::json result = nlohmann::json::object();
    if (sqlite3_step(statement) == SQLITE_ROW)
        result = rowToJson(statement);
    sqlite3_finalize(statement);
    return result;
}
