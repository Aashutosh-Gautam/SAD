#include "scoring.hpp"
#include <windows.h>
#include <winhttp.h>
#include <fstream>
#include <sstream>
#include <algorithm>
#include <cmath>

#pragma comment(lib, "winhttp.lib")

namespace {
nlohmann::json readFallback() {
    std::ifstream file("data/scores_fallback.json");
    if (file) {
        try { nlohmann::json j; file >> j; j["source"] = "fallback"; return j; } catch (...) {}
    }
    return {
        {"source","fallback"},
        {"profiles",{{"balanced",{{"weights",{{"cpu",0.30},{"gpu",0.30},{"ram",0.25},{"storage",0.15}}}}}}}},
        {"active_score_table",{{"ram",nlohmann::json::array()}},
         {"tiers",{{"Good",{{"budget_npr",18000},{"label","Essential"},{"affiliate","https://example.com/proto?ref=proto"}}}}}},
        {"rules",nlohmann::json::array()}
    };
}

nlohmann::json fetchRemote(const std::wstring& url) {
    URL_COMPONENTS parts{};
    parts.dwStructSize = sizeof(parts);
    wchar_t host[256] = {};
    wchar_t path[1024] = {};
    parts.lpszHostName = host;
    parts.dwHostNameLength = ARRAYSIZE(host);
    parts.lpszUrlPath = path;
    parts.dwUrlPathLength = ARRAYSIZE(path);
    if (!WinHttpCrackUrl(url.c_str(), 0, 0, &parts)) return nullptr;
    HINTERNET session = WinHttpOpen(L"PC-Hardware-Profiler/1.0",
                                    WINHTTP_ACCESS_TYPE_DEFAULT_PROXY,
                                    WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    if (!session) return nullptr;
    WinHttpSetTimeouts(session, 1000, 1000, 1000, 1500);
    HINTERNET connect = WinHttpConnect(session, host, parts.nPort, 0);
    if (!connect) { WinHttpCloseHandle(session); return nullptr; }
    DWORD flags = parts.nScheme == INTERNET_SCHEME_HTTPS ? WINHTTP_FLAG_SECURE : 0;
    HINTERNET request = WinHttpOpenRequest(connect, L"GET", path, nullptr,
                                           WINHTTP_NO_REFERER,
                                           WINHTTP_DEFAULT_ACCEPT_TYPES, flags);
    nlohmann::json result = nullptr;
    if (request) {
        if (WinHttpSendRequest(request, WINHTTP_NO_ADDITIONAL_HEADERS, 0,
                               WINHTTP_NO_REQUEST_DATA, 0, 0, 0) &&
            WinHttpReceiveResponse(request, nullptr)) {
            std::string body;
            while (true) {
                DWORD available = 0;
                if (!WinHttpQueryDataAvailable(request, &available)) break;
                if (available == 0) break;
                std::string chunk(available, '\0');
                DWORD read = 0;
                if (!WinHttpReadData(request, chunk.data(), available, &read)) break;
                body.append(chunk.data(), read);
                if (read == 0) break;
            }
            try {
                result = nlohmann::json::parse(body);
                if (!result.contains("profiles")) result = nullptr;
            } catch (...) { result = nullptr; }
        }
        WinHttpCloseHandle(request);
    }
    WinHttpCloseHandle(connect);
    WinHttpCloseHandle(session);
    return result;
}
}

nlohmann::json loadScores() {
    wchar_t env[1024] = {};
    DWORD len = GetEnvironmentVariableW(L"HWP_SCORE_API", env, ARRAYSIZE(env));
    if (len > 0) {
        nlohmann::json remote = fetchRemote(env);
        if (!remote.is_null()) {
            remote["source"] = "remote";
            return remote;
        }
    }
    return readFallback();
}

ScoreResult calculateScores(const HardwareProfile& h, const std::string& profile,
                            const nlohmann::json& scores) {
    ScoreResult r;
    std::string cpu = h.cpu_name;
    std::transform(cpu.begin(), cpu.end(), cpu.begin(), [](unsigned char c){ return static_cast<char>(std::tolower(c)); });
    if (cpu.find("i9") != std::string::npos || cpu.find("ryzen 9") != std::string::npos) r.cpu_score = 92;
    else if (cpu.find("i7") != std::string::npos || cpu.find("ryzen 7") != std::string::npos) r.cpu_score = 84;
    else if (cpu.find("i5") != std::string::npos || cpu.find("ryzen 5") != std::string::npos) r.cpu_score = 68;
    else if (cpu.find("i3") != std::string::npos || cpu.find("ryzen 3") != std::string::npos) r.cpu_score = 48;
    else r.cpu_score = 55;

    std::string gpu = h.gpu_name;
    std::transform(gpu.begin(), gpu.end(), gpu.begin(), [](unsigned char c){ return static_cast<char>(std::tolower(c)); });
    if (gpu.find("4090") != std::string::npos || gpu.find("7900") != std::string::npos) r.gpu_score = 98;
    else if (gpu.find("4070") != std::string::npos || gpu.find("7800") != std::string::npos) r.gpu_score = 86;
    else if (gpu.find("3060") != std::string::npos || gpu.find("6700") != std::string::npos) r.gpu_score = 72;
    else if (gpu.find("1650") != std::string::npos || gpu.find("6600") != std::string::npos) r.gpu_score = 58;
    else if (gpu.find("integrated") != std::string::npos || gpu.find("uhd") != std::string::npos ||
             gpu.find("radeon") != std::string::npos) r.gpu_score = 42;
    else r.gpu_score = h.gpu_vram_mb >= 8192 ? 78 : 48;

    double gb = h.ram_total_mb / 1024.0;
    r.ram_score = gb >= 64 ? 100 : gb >= 32 ? 92 : gb >= 16 ? 78 : gb >= 8 ? 55 : 35;

    std::string storage = h.storage_summary;
    std::transform(storage.begin(), storage.end(), storage.begin(), [](unsigned char c){ return static_cast<char>(std::tolower(c)); });
    r.storage_score = storage.find("nvme") != std::string::npos ? 92 :
                      storage.find("ssd") != std::string::npos ? 68 : 35;

    double wc = 0.30, wg = 0.30, wr = 0.25, ws = 0.15;
    try {
        auto profileJson = scores.at("profiles").at(profile);
        auto w = profileJson.at("weights");
        wc = w.value("cpu", wc); wg = w.value("gpu", wg);
        wr = w.value("ram", wr); ws = w.value("storage", ws);
    } catch (...) {}
    r.overall_score = r.cpu_score * wc + r.gpu_score * wg + r.ram_score * wr + r.storage_score * ws;
    r.overall_score = std::round(r.overall_score * 10.0) / 10.0;
    return r;
}

nlohmann::json evaluateProfile(const HardwareProfile& h, const ScoreResult& r,
                               const std::string& profile, const nlohmann::json& scores) {
    nlohmann::json bottlenecks = nlohmann::json::array();
    if (r.gpu_score - r.cpu_score >= 20) {
        bottlenecks.push_back({{"id","gpu_cpu_gap"},{"title","CPU may hold back the GPU"},
                               {"severity","high"},{"detail","Your GPU score is substantially ahead of your CPU score."}});
    }
    if (h.ram_total_mb < 16384) {
        bottlenecks.push_back({{"id","low_ram"},{"title","Low memory capacity"},
                               {"severity","medium"},{"detail","At least 16 GB is recommended for a responsive experience."}});
    }
    if (h.ram_dimm_count == 1) {
        bottlenecks.push_back({{"id","dual_channel"},{"title","Memory channel mismatch"},
                               {"severity","low"},{"detail","A matched two-DIMM kit may improve memory bandwidth."}});
    }
    if (h.storage_summary.find("HDD") != std::string::npos ||
        h.storage_summary.find("Unknown") != std::string::npos) {
        bottlenecks.push_back({{"id","boot_hdd"},{"title","HDD or unknown system storage"},
                               {"severity","high"},{"detail","Move Windows and key applications to an SSD or NVMe drive."}});
    }
    nlohmann::json tiers = nlohmann::json::array();
    nlohmann::json tierConfig = scores.value("tiers", nlohmann::json::object());
    for (const char* name : {"Good","Better","Best"}) {
        if (!tierConfig.contains(name)) continue;
        auto t = tierConfig[name];
        tiers.push_back({
            {"name",name},{"label",t.value("label","Upgrade")},
            {"budget_npr",t.value("budget_npr",0)},
            {"affiliate_url",t.value("affiliate","https://example.com/proto?ref=proto")},
            {"affiliate_disclaimer","Prototype sample link - not a live purchase offer"}
        });
    }
    nlohmann::json result;
    result["profile"] = profile;
    result["profile_description"] = scores.value("profiles", nlohmann::json::object())
        .value(profile, nlohmann::json::object()).value("description","Custom performance profile");
    result["scores"] = {{"cpu",r.cpu_score},{"gpu",r.gpu_score},{"ram",r.ram_score},{"storage",r.storage_score},{"overall",r.overall_score}};
    result["bottlenecks"] = bottlenecks;
    result["upgrades"] = tiers;
    result["hardware"] = {
        {"pc_name",h.pc_name},{"hardware_uuid",h.hardware_uuid},{"cpu",h.cpu_name},{"cpu_cores",h.cpu_cores},
        {"cpu_threads",h.cpu_threads},{"gpu",h.gpu_name},{"gpu_vram_mb",h.gpu_vram_mb},
        {"ram",h.ram_summary},{"storage",h.storage_summary}
    };
    return result;
}
