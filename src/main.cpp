#include "httplib.h"
#include "nlohmann/json.hpp"
#include "db.hpp"
#include "scanner.hpp"
#include "scorer.hpp"

#include <windows.h>
#include <shellapi.h>

#include <chrono>
#include <filesystem>
#include <iostream>
#include <set>
#include <string>
#include <thread>

namespace fs = std::filesystem;

namespace {
fs::path executableDirectory() {
    char modulePath[MAX_PATH] = {};
    DWORD length = GetModuleFileNameA(nullptr, modulePath, MAX_PATH);
    if (length == 0 || length == MAX_PATH) return fs::current_path();
    fs::path executable(modulePath);
    return executable.parent_path().lexically_normal();
}

bool validProfile(const std::string& profile) {
    static const std::set<std::string> profiles{
        "Gaming", "Creator", "Office / Student", "Balanced"
    };
    return profiles.find(profile) != profiles.end();
}

void openBrowser() {
    std::this_thread::sleep_for(std::chrono::milliseconds(600));
    ShellExecuteA(nullptr, "open", "http://127.0.0.1:8765/",
                  nullptr, nullptr, SW_SHOWNORMAL);
}

void setJsonResponse(httplib::Response& response, const nlohmann::json& body,
                     int status = 200) {
    response.status = status;
    response.set_content(body.dump(), "application/json");
}
}

int main() {
    try {
        fs::path root = executableDirectory();
        fs::path webDir = root / "web";
        fs::path dataDir = root / "data";
        fs::create_directories(dataDir);

        if (!fs::exists(webDir)) {
            std::cerr << "Dashboard assets not found at " << webDir.string() << "\n";
            return 1;
        }

        Database database((dataDir / "profiler.db").string());

        httplib::Server server;
        server.set_payload_max_length(1024 * 1024);
        server.set_tcp_nodelay(true);

        server.Get("/api/health", [](const httplib::Request&, httplib::Response& response) {
            setJsonResponse(response, {{"status", "ok"}});
        });

        server.Post("/api/scan", [&database](const httplib::Request& request,
                                             httplib::Response& response) {
            nlohmann::json body;
            try {
                body = nlohmann::json::parse(request.body);
            } catch (const nlohmann::json::parse_error&) {
                setJsonResponse(response, {{"error", "Invalid JSON"}}, 400);
                return;
            }

            std::string profile = body.value("profile", "");
            if (!validProfile(profile)) {
                setJsonResponse(response,
                    {{"error", "Profile must be Gaming, Creator, Office / Student, or Balanced"}},
                    400);
                return;
            }

            try {
                ScanHardware hardware = scanHardware();
                ScoreBreakdown breakdown = calculateScore(hardware, profile);
                nlohmann::json raw = hardwareToJson(hardware, profile, breakdown);
                SavedScan saved = database.insertScan(profile, breakdown.score, hardware, raw);
                nlohmann::json record = database.fetchScan(saved.id);
                if (record.is_null() || record.empty()) {
                    setJsonResponse(response, raw);
                } else {
                    setJsonResponse(response, record);
                }
            } catch (const std::exception& error) {
                setJsonResponse(response, {{"error", error.what()}}, 500);
            }
        });

        server.Get("/api/history", [&database](const httplib::Request&,
                                               httplib::Response& response) {
            try {
                setJsonResponse(response, database.fetchHistory());
            } catch (const std::exception& error) {
                setJsonResponse(response, {{"error", error.what()}}, 500);
            }
        });

        server.Get("/api/leaderboard", [&database](const httplib::Request& request,
                                                   httplib::Response& response) {
            std::string profile = request.has_param("profile")
                ? request.get_param_value("profile")
                : "";
            if (!profile.empty() && !validProfile(profile)) {
                setJsonResponse(response,
                    {{"error", "Profile must be Gaming, Creator, Office / Student, or Balanced"}},
                    400);
                return;
            }
            try {
                setJsonResponse(response, database.fetchLeaderboard(profile));
            } catch (const std::exception& error) {
                setJsonResponse(response, {{"error", error.what()}}, 500);
            }
        });

        server.Get(R"(/api/scan/(\d+))", [&database](const httplib::Request& request,
                                                     httplib::Response& response) {
            if (request.matches.size() < 2) {
                setJsonResponse(response, {{"error", "Invalid scan id"}}, 400);
                return;
            }
            try {
                int id = std::stoi(request.matches[1].str());
                nlohmann::json record = database.fetchScan(id);
                if (record.empty()) {
                    setJsonResponse(response, {{"error", "Scan not found"}}, 404);
                } else {
                    setJsonResponse(response, record);
                }
            } catch (...) {
                setJsonResponse(response, {{"error", "Invalid scan id"}}, 400);
            }
        });

        server.set_mount_point("/", webDir.string());

        if (!server.bind_to_port("127.0.0.1", 8765)) {
            std::cerr << "Could not bind HTTP server to 127.0.0.1:8765\n";
            return 1;
        }

        std::thread browser(openBrowser);
        browser.detach();

        std::cout << "SAD is running at http://127.0.0.1:8765\n";
        server.listen_after_bind();
    } catch (const std::exception& error) {
        std::cerr << "Fatal error: " << error.what() << "\n";
        return 1;
    }
    return 0;
}
