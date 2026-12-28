#define WIN32_LEAN_AND_MEAN
#include "hw_detect.hpp"
#include "scoring.hpp"
#include "db.hpp"
#include "httplib.h"
#include "nlohmann/json.hpp"
#include <windows.h>
#include <shellapi.h>
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>

namespace {
bool isElevated() {
    BOOL elevated = FALSE;
    HANDLE token = nullptr;
    if (!OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &token)) return false;
    TOKEN_ELEVATION elevation{};
    DWORD size = 0;
    if (GetTokenInformation(token, TokenElevation, &elevation, sizeof(elevation), &size))
        elevated = elevation.TokenIsElevated;
    CloseHandle(token);
    return elevated == TRUE;
}

bool validProfile(const std::string& profile) {
    return profile == "office_student" || profile == "gaming" ||
           profile == "creator" || profile == "balanced";
}

nlohmann::json readScoresFile(const std::string& path) {
    std::ifstream file(path);
    if (!file) return nlohmann::json::object();
    try { nlohmann::json j; file >> j; return j; } catch (...) { return nlohmann::json::object(); }
}
}

int main() {
    bool admin = isElevated();
    if (!admin) std::cerr << "[Warning] Administrator privileges are required for complete hardware detection.\n";

    try {
        Database db("hardware_profiler.db");
        nlohmann::json scores = loadScores();
        std::string scoreSource = scores.value("source", "fallback");

        httplib::Server server;
        server.set_payload_max_length(1024 * 1024);

        server.set_logger([](const httplib::Request& req, const httplib::Response& res) {
            std::cout << req.method << " " << req.path << " " << res.status << "\n";
        });

        server.Get("/api/health", [admin, &scoreSource](const httplib::Request&, httplib::Response& res) {
            nlohmann::json body = {{"status","ok"},{"admin",admin},{"score_source",scoreSource}};
            res.set_content(body.dump(), "application/json");
        });

        server.Get("/api/scores", [&scores](const httplib::Request& req, httplib::Response& res) {
            std::string profile = req.has_param("profile") ? req.get_param_value("profile") : "balanced";
            if (!validProfile(profile)) {
                res.status = 400;
                res.set_content(nlohmann::json({{"error","invalid profile"}}).dump(), "application/json");
                return;
            }
            nlohmann::json response = scores;
            response["active_profile"] = profile;
            res.set_content(response.dump(), "application/json");
        });

        server.Post("/api/scan", [&db, &scores](const httplib::Request& req, httplib::Response& res) {
            nlohmann::json input;
            try { input = nlohmann::json::parse(req.body); } catch (...) {
                res.status = 400;
                res.set_content(nlohmann::json({{"error","Invalid JSON"}}).dump(), "application/json");
                return;
            }
            std::string profile = input.value("profile", "balanced");
            if (!validProfile(profile)) {
                res.status = 400;
                res.set_content(nlohmann::json({{"error","Invalid profile"}}).dump(), "application/json");
                return;
            }
            HardwareProfile hardware = detectHardware();
            ScoreResult result = calculateScores(hardware, profile, scores);
            db.upsert(hardware, profile, result);
            nlohmann::json payload = evaluateProfile(hardware, result, profile, scores);
            payload["score_source"] = scores.value("source", "fallback");
            payload["admin"] = isElevated();
            res.set_content(payload.dump(), "application/json");
        });

        server.Get("/api/leaderboard", [&db](const httplib::Request& req, httplib::Response& res) {
            std::string profile = req.has_param("profile") ? req.get_param_value("profile") : "balanced";
            if (!validProfile(profile)) {
                res.status = 400;
                res.set_content(nlohmann::json({{"error","invalid profile"}}).dump(), "application/json");
                return;
            }
            nlohmann::json body = {{"profile",profile},{"entries",db.leaderboard(profile)}};
            res.set_content(body.dump(), "application/json");
        });

        server.Get("/api/history", [&db](const httplib::Request& req, httplib::Response& res) {
            std::string uuid = req.has_param("uuid") ? req.get_param_value("uuid") : "";
            std::string profile = req.has_param("profile") ? req.get_param_value("profile") : "balanced";
            if (uuid.empty() || uuid.size() > 128 || !validProfile(profile)) {
                res.status = 400;
                res.set_content(nlohmann::json({{"error","invalid uuid or profile"}}).dump(), "application/json");
                return;
            }
            nlohmann::json body = {{"hardware_uuid",uuid},{"profile",profile},{"entries",db.history(uuid, profile)}};
            res.set_content(body.dump(), "application/json");
        });

        server.set_mount_point("/", "./web");
        if (!server.bind_to_port("127.0.0.1", 8765)) {
            std::cerr << "Failed to bind localhost port 8765\n";
            return 1;
        }

        std::cout << "PC Hardware Profiler running at http://127.0.0.1:8765\n";
        server.listen_after_bind();
    } catch (const std::exception& error) {
        std::cerr << "Fatal: " << error.what() << "\n";
        return 1;
    }
    return 0;
}
