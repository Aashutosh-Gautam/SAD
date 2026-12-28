#include "db.hpp"
#include "sqlite3.h"
#include <chrono>
#include <ctime>
#include <iomanip>
#include <sstream>
#include <stdexcept>

namespace {
std::string nowUtc() {
    auto now = std::chrono::system_clock::now();
    std::time_t t = std::chrono::system_clock::to_time_t(now);
    std::tm tm{};
#ifdef _WIN32
    gmtime_s(&tm, &t);
#else
    gmtime_r(&t, &tm);
#endif
    std::ostringstream out;
    out << std::put_time(&tm, "%Y-%m-%dT%H:%M:%SZ");
    return out.str();
}

void bindText(sqlite3_stmt* stmt, int index, const std::string& value) {
    sqlite3_bind_text(stmt, index, value.c_str(), -1, SQLITE_TRANSIENT);
}

int bindRow(sqlite3_stmt* stmt, int& i, const std::string& value) {
    bindText(stmt, i++, value);
    return i;
}
}

Database::Database(const std::string& path) {
    if (sqlite3_open(path.c_str(), &db_) != SQLITE_OK) {
        std::string message = db_ ? sqlite3_errmsg(db_) : "unable to open SQLite";
        if (db_) sqlite3_close(db_);
        db_ = nullptr;
        throw std::runtime_error(message);
    }
    const char* schema = R"SQL(
CREATE TABLE IF NOT EXISTS pc_leaderboard (
  hardware_uuid TEXT NOT NULL,
  profile TEXT NOT NULL,
  pc_name TEXT NOT NULL,
  spec_hash TEXT NOT NULL,
  cpu_name TEXT NOT NULL,
  gpu_name TEXT NOT NULL,
  ram_summary TEXT NOT NULL,
  storage_summary TEXT NOT NULL,
  cpu_score REAL NOT NULL,
  gpu_score REAL NOT NULL,
  ram_score REAL NOT NULL,
  storage_score REAL NOT NULL,
  overall_score REAL NOT NULL,
  revision INTEGER NOT NULL DEFAULT 1,
  first_scanned_at TEXT NOT NULL,
  last_scanned_at TEXT NOT NULL,
  PRIMARY KEY (hardware_uuid, profile)
);
CREATE TABLE IF NOT EXISTS scan_history (
  id INTEGER PRIMARY KEY AUTOINCREMENT,
  hardware_uuid TEXT NOT NULL,
  profile TEXT NOT NULL,
  revision INTEGER NOT NULL,
  spec_hash TEXT NOT NULL,
  cpu_name TEXT NOT NULL,
  gpu_name TEXT NOT NULL,
  ram_summary TEXT NOT NULL,
  storage_summary TEXT NOT NULL,
  overall_score REAL NOT NULL,
  recorded_at TEXT NOT NULL
);
)SQL";
    char* error = nullptr;
    if (sqlite3_exec(db_, schema, nullptr, nullptr, &error) != SQLITE_OK) {
        std::string message = error ? error : "schema error";
        sqlite3_free(error);
        throw std::runtime_error(message);
    }
}

Database::~Database() {
    if (db_) sqlite3_close(db_);
}

void Database::upsert(const HardwareProfile& h, const std::string& profile, const ScoreResult& s) {
    std::string oldHash;
    int oldRevision = 0;
    sqlite3_stmt* select = nullptr;
    const char* selectSql =
        "SELECT spec_hash, revision, cpu_name, gpu_name, ram_summary, storage_summary, overall_score "
        "FROM pc_leaderboard WHERE hardware_uuid=?1 AND profile=?2";
    if (sqlite3_prepare_v2(db_, selectSql, -1, &select, nullptr) == SQLITE_OK) {
        bindText(select, 1, h.hardware_uuid);
        bindText(select, 2, profile);
        if (sqlite3_step(select) == SQLITE_ROW) {
            oldHash = reinterpret_cast<const char*>(sqlite3_column_text(select, 0));
            oldRevision = sqlite3_column_int(select, 1);
        }
        sqlite3_finalize(select);
    }

    std::string stamp = nowUtc();
    if (!oldHash.empty() && oldHash != h.spec_hash) {
        sqlite3_stmt* arch = nullptr;
        sqlite3_prepare_v2(db_,
            "INSERT INTO scan_history(hardware_uuid,profile,revision,spec_hash,cpu_name,gpu_name,"
            "ram_summary,storage_summary,overall_score,recorded_at) "
            "SELECT hardware_uuid,profile,revision,spec_hash,cpu_name,gpu_name,ram_summary,"
            "storage_summary,overall_score,last_scanned_at FROM pc_leaderboard "
            "WHERE hardware_uuid=?1 AND profile=?2", -1, &arch, nullptr);
        bindText(arch, 1, h.hardware_uuid); bindText(arch, 2, profile);
        sqlite3_step(arch); sqlite3_finalize(arch);
        ++oldRevision;
    } else if (oldHash.empty()) {
        oldRevision = 1;
    }

    if (oldHash.empty()) {
        sqlite3_stmt* stmt = nullptr;
        sqlite3_prepare_v2(db_,
            "INSERT INTO pc_leaderboard(hardware_uuid,profile,pc_name,spec_hash,cpu_name,gpu_name,"
            "ram_summary,storage_summary,cpu_score,gpu_score,ram_score,storage_score,overall_score,"
            "revision,first_scanned_at,last_scanned_at) VALUES(?1,?2,?3,?4,?5,?6,?7,?8,?9,?10,?11,?12,?13,?14,?15,?16)",
            -1, &stmt, nullptr);
        int i = 1;
        bindText(stmt, i++, h.hardware_uuid); bindText(stmt, i++, profile); bindText(stmt, i++, h.pc_name);
        bindText(stmt, i++, h.spec_hash); bindText(stmt, i++, h.cpu_name); bindText(stmt, i++, h.gpu_name);
        bindText(stmt, i++, h.ram_summary); bindText(stmt, i++, h.storage_summary);
        sqlite3_bind_double(stmt, i++, s.cpu_score); sqlite3_bind_double(stmt, i++, s.gpu_score);
        sqlite3_bind_double(stmt, i++, s.ram_score); sqlite3_bind_double(stmt, i++, s.storage_score);
        sqlite3_bind_double(stmt, i++, s.overall_score); sqlite3_bind_int(stmt, i++, 1);
        bindText(stmt, i++, stamp); bindText(stmt, i++, stamp);
        if (sqlite3_step(stmt) != SQLITE_DONE) throw std::runtime_error(sqlite3_errmsg(db_));
        sqlite3_finalize(stmt);
    } else if (oldHash == h.spec_hash) {
        sqlite3_stmt* stmt = nullptr;
        sqlite3_prepare_v2(db_,
            "UPDATE pc_leaderboard SET pc_name=?1,last_scanned_at=?2 "
            "WHERE hardware_uuid=?3 AND profile=?4", -1, &stmt, nullptr);
        bindText(stmt, 1, h.pc_name); bindText(stmt, 2, stamp);
        bindText(stmt, 3, h.hardware_uuid); bindText(stmt, 4, profile);
        sqlite3_step(stmt); sqlite3_finalize(stmt);
    } else {
        sqlite3_stmt* stmt = nullptr;
        sqlite3_prepare_v2(db_,
            "UPDATE pc_leaderboard SET pc_name=?1,spec_hash=?2,cpu_name=?3,gpu_name=?4,"
            "ram_summary=?5,storage_summary=?6,cpu_score=?7,gpu_score=?8,ram_score=?9,"
            "storage_score=?10,overall_score=?11,revision=?12,last_scanned_at=?13 "
            "WHERE hardware_uuid=?14 AND profile=?15", -1, &stmt, nullptr);
        int i = 1;
        bindText(stmt, i++, h.pc_name); bindText(stmt, i++, h.spec_hash);
        bindText(stmt, i++, h.cpu_name); bindText(stmt, i++, h.gpu_name);
        bindText(stmt, i++, h.ram_summary); bindText(stmt, i++, h.storage_summary);
        sqlite3_bind_double(stmt, i++, s.cpu_score); sqlite3_bind_double(stmt, i++, s.gpu_score);
        sqlite3_bind_double(stmt, i++, s.ram_score); sqlite3_bind_double(stmt, i++, s.storage_score);
        sqlite3_bind_double(stmt, i++, s.overall_score); sqlite3_bind_int(stmt, i++, oldRevision);
        bindText(stmt, i++, stamp); bindText(stmt, i++, h.hardware_uuid); bindText(stmt, i++, profile);
        sqlite3_step(stmt); sqlite3_finalize(stmt);
    }
}

nlohmann::json Database::leaderboard(const std::string& profile) const {
    nlohmann::json out = nlohmann::json::array();
    sqlite3_stmt* stmt = nullptr;
    sqlite3_prepare_v2(db_,
        "SELECT hardware_uuid,pc_name,cpu_name,gpu_name,ram_summary,storage_summary,"
        "overall_score,revision,last_scanned_at FROM pc_leaderboard "
        "WHERE profile=?1 ORDER BY overall_score DESC, last_scanned_at DESC", -1, &stmt, nullptr);
    bindText(stmt, 1, profile);
    int rank = 1;
    while (sqlite3_step(stmt) == SQLITE_ROW) {
        out.push_back({
            {"rank",rank++},
            {"hardware_uuid",reinterpret_cast<const char*>(sqlite3_column_text(stmt,0))},
            {"pc_name",reinterpret_cast<const char*>(sqlite3_column_text(stmt,1))},
            {"cpu_name",reinterpret_cast<const char*>(sqlite3_column_text(stmt,2))},
            {"gpu_name",reinterpret_cast<const char*>(sqlite3_column_text(stmt,3))},
            {"ram_summary",reinterpret_cast<const char*>(sqlite3_column_text(stmt,4))},
            {"storage_summary",reinterpret_cast<const char*>(sqlite3_column_text(stmt,5))},
            {"overall_score",sqlite3_column_double(stmt,6)},
            {"revision",sqlite3_column_int(stmt,7)},
            {"last_scanned_at",reinterpret_cast<const char*>(sqlite3_column_text(stmt,8))}
        });
    }
    sqlite3_finalize(stmt);
    return out;
}

nlohmann::json Database::history(const std::string& uuid, const std::string& profile) const {
    nlohmann::json out = nlohmann::json::array();
    sqlite3_stmt* stmt = nullptr;
    sqlite3_prepare_v2(db_,
        "SELECT revision,spec_hash,cpu_name,gpu_name,ram_summary,storage_summary,"
        "overall_score,recorded_at FROM scan_history "
        "WHERE hardware_uuid=?1 AND profile=?2 ORDER BY revision DESC", -1, &stmt, nullptr);
    bindText(stmt, 1, uuid); bindText(stmt, 2, profile);
    while (sqlite3_step(stmt) == SQLITE_ROW) {
        out.push_back({
            {"revision",sqlite3_column_int(stmt,0)},
            {"spec_hash",reinterpret_cast<const char*>(sqlite3_column_text(stmt,1))},
            {"cpu_name",reinterpret_cast<const char*>(sqlite3_column_text(stmt,2))},
            {"gpu_name",reinterpret_cast<const char*>(sqlite3_column_text(stmt,3))},
            {"ram_summary",reinterpret_cast<const char*>(sqlite3_column_text(stmt,4))},
            {"storage_summary",reinterpret_cast<const char*>(sqlite3_column_text(stmt,5))},
            {"overall_score",sqlite3_column_double(stmt,6)},
            {"recorded_at",reinterpret_cast<const char*>(sqlite3_column_text(stmt,7))}
        });
    }
    sqlite3_finalize(stmt);
    return out;
}
