#define WIN32_LEAN_AND_MEAN
#include "hw_detect.hpp"
#include <windows.h>
#include <dxgi.h>
#include <wbemidl.h>
#include <comdef.h>
#include <algorithm>
#include <cctype>
#include <cstring>
#include <sstream>
#include <vector>

#pragma comment(lib, "wbemuuid.lib")

namespace {
uint64_t fnv1a(const std::string& value) {
    uint64_t h = 1469598103934665603ULL;
    for (unsigned char c : value) {
        h ^= c;
        h *= 1099511628211ULL;
    }
    return h;
}

std::string wideToUtf8(const wchar_t* value) {
    if (!value) return {};
    int size = WideCharToMultiByte(CP_UTF8, 0, value, -1, nullptr, 0, nullptr, nullptr);
    if (size <= 0) return {};
    std::string out(static_cast<size_t>(size - 1), '\0');
    WideCharToMultiByte(CP_UTF8, 0, value, -1, out.data(), size - 1, nullptr, nullptr);
    return out;
}

std::string regString(HKEY root, const wchar_t* subkey, const wchar_t* name) {
    HKEY key = nullptr;
    wchar_t buf[512] = {};
    DWORD size = sizeof(buf);
    if (RegOpenKeyExW(root, subkey, 0, KEY_READ, &key) != ERROR_SUCCESS) return {};
    DWORD type = 0;
    LSTATUS status = RegQueryValueExW(key, name, nullptr, &type, reinterpret_cast<LPBYTE>(buf), &size);
    RegCloseKey(key);
    if (status != ERROR_SUCCESS || (type != REG_SZ && type != REG_EXPAND_SZ)) return {};
    return wideToUtf8(buf);
}

std::wstring utf16(const std::string& s) {
    if (s.empty()) return {};
    int n = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), -1, nullptr, 0);
    std::wstring out(static_cast<size_t>(n), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.c_str(), -1, out.data(), n);
    if (!out.empty() && out.back() == L'\0') out.pop_back();
    return out;
}

std::string wmiProperty(IEnumWbemClassObject* enumerator, const wchar_t* property) {
    if (!enumerator) return {};
    IWbemClassObject* object = nullptr;
    ULONG returned = 0;
    if (FAILED(enumerator->Next(5000, 1, &object, &returned)) || returned == 0 || !object) return {};
    VARIANT value;
    VariantInit(&value);
    if (SUCCEEDED(object->Get(property, 0, &value, nullptr, nullptr))) {
        std::string result;
        if (value.vt == VT_BSTR) result = wideToUtf8(value.bstrVal);
        else if (value.vt == VT_I4) result = std::to_string(value.lVal);
        else if (value.vt == VT_UI4) result = std::to_string(value.ulVal);
        else if (value.vt == VT_I8) result = std::to_string(value.llVal);
        else if (value.vt == VT_UI8) result = std::to_string(value.ullVal);
        VariantClear(&value);
        object->Release();
        return result;
    }
    VariantClear(&value);
    object->Release();
    return {};
}

std::vector<std::string> wmiStorageNames() {
    std::vector<std::string> names;
    IWbemLocator* locator = nullptr;
    IWbemServices* services = nullptr;
    if (FAILED(CoCreateInstance(CLSID_WbemLocator, nullptr, CLSCTX_INPROC_SERVER,
                                IID_IWbemLocator, reinterpret_cast<void**>(&locator)))) return names;
    if (FAILED(locator->ConnectServer(_bstr_t(L"ROOT\\\\CIMV2"), nullptr, nullptr, nullptr, 0, nullptr, nullptr, &services))) {
        locator->Release();
        return names;
    }
    IEnumWbemClassObject* enumerator = nullptr;
    HRESULT hr = services->ExecQuery(_bstr_t(L"WQL"),
        _bstr_t(L"SELECT Model,MediaType FROM Win32_DiskDrive"),
        WBEM_FLAG_FORWARD_ONLY | WBEM_FLAG_RETURN_IMMEDIATELY, nullptr, &enumerator);
    if (SUCCEEDED(hr) && enumerator) {
        while (true) {
            IWbemClassObject* object = nullptr;
            ULONG returned = 0;
            if (enumerator->Next(5000, 1, &object, &returned) != S_OK || returned == 0) break;
            VARIANT model, media;
            VariantInit(&model); VariantInit(&media);
            std::string label;
            if (SUCCEEDED(object->Get(L"Model", 0, &model, nullptr, nullptr)) && model.vt == VT_BSTR)
                label = wideToUtf8(model.bstrVal);
            if (SUCCEEDED(object->Get(L"MediaType", 0, &media, nullptr, nullptr)) && media.vt == VT_BSTR) {
                std::string mediaText = wideToUtf8(media.bstrVal);
                std::transform(mediaText.begin(), mediaText.end(), mediaText.begin(),
                               [](unsigned char c){ return static_cast<char>(std::toupper(c)); });
                if (mediaText.find("SSD") != std::string::npos) label += " [SSD]";
                else if (!label.empty()) label += " [Storage]";
            }
            if (!label.empty()) names.push_back(label);
            VariantClear(&model); VariantClear(&media);
            object->Release();
        }
        enumerator->Release();
    }
    services->Release();
    locator->Release();
    return names;
}
}

HardwareProfile detectHardware() {
    HardwareProfile h;
    wchar_t computerName[256] = {};
    DWORD size = sizeof(computerName) / sizeof(wchar_t);
    if (GetComputerNameW(computerName, &size)) h.pc_name = wideToUtf8(computerName);
    else h.pc_name = "This PC";

    h.cpu_name = regString(HKEY_LOCAL_MACHINE, L"HARDWARE\\DESCRIPTION\\System\\CentralProcessor\\0",
                           L"ProcessorNameString");
    if (h.cpu_name.empty()) h.cpu_name = "Unknown CPU";
    SYSTEM_INFO si{};
    GetSystemInfo(&si);
    h.cpu_cores = static_cast<int>(si.dwNumberOfProcessors);
    h.cpu_threads = h.cpu_cores;

    ULONGLONG ramMb = 0;
    GetPhysicallyInstalledSystemMemory(&ramMb);
    h.ram_total_mb = ramMb / 1024;
    h.ram_summary = std::to_string(h.ram_total_mb / 1024) + " GB " + h.ram_type;

    CoInitializeEx(nullptr, COINIT_MULTITHREADED);

    IWbemLocator* locator = nullptr;
    IWbemServices* services = nullptr;
    if (SUCCEEDED(CoCreateInstance(CLSID_WbemLocator, nullptr, CLSCTX_INPROC_SERVER,
                                   IID_IWbemLocator, reinterpret_cast<void**>(&locator)))) {
        if (SUCCEEDED(locator->ConnectServer(_bstr_t(L"ROOT\\\\CIMV2"), nullptr, nullptr, nullptr, 0, nullptr, nullptr, &services))) {
            IEnumWbemClassObject* enumerator = nullptr;
            if (SUCCEEDED(services->ExecQuery(_bstr_t(L"WQL"),
                _bstr_t(L"SELECT Capacity,MemoryType,ConfiguredClockSpeed FROM Win32_PhysicalMemory"),
                WBEM_FLAG_FORWARD_ONLY | WBEM_FLAG_RETURN_IMMEDIATELY, nullptr, &enumerator)) && enumerator) {
                int count = 0;
                uint64_t bytes = 0;
                while (true) {
                    IWbemClassObject* object = nullptr;
                    ULONG returned = 0;
                    if (enumerator->Next(5000, 1, &object, &returned) != S_OK || returned == 0) break;
                    ++count;
                    VARIANT capacity;
                    VariantInit(&capacity);
                    if (SUCCEEDED(object->Get(L"Capacity", 0, &capacity, nullptr, nullptr)) &&
                        (capacity.vt == VT_BSTR)) bytes += _wtoi64(capacity.bstrVal);
                    VariantClear(&capacity);
                    object->Release();
                }
                h.ram_dimm_count = count;
                if (bytes > 0) h.ram_total_mb = bytes / (1024 * 1024);
                enumerator->Release();
            }
            services->Release();
        }
        locator->Release();
    }

    h.ram_summary = std::to_string(h.ram_total_mb / 1024) + " GB " + h.ram_type +
                    (h.ram_dimm_count > 0 ? " (" + std::to_string(h.ram_dimm_count) + " DIMMs)" : "");

    IDXGIFactory1* factory = nullptr;
    if (SUCCEEDED(CreateDXGIFactory1(IID_PPV_ARGS(&factory)))) {
        IDXGIAdapter1* adapter = nullptr;
        for (UINT i = 0; factory->EnumAdapters1(i, &adapter) != DXGI_ERROR_NOT_FOUND; ++i) {
            if (!adapter) continue;
            DXGI_ADAPTER_DESC1 desc{};
            if (SUCCEEDED(adapter->GetDesc1(&desc)) && !(desc.Flags & DXGI_ADAPTER_FLAG_SOFTWARE)) {
                h.gpu_name = wideToUtf8(desc.Description);
                h.gpu_vram_mb = desc.DedicatedVideoMemory / (1024 * 1024);
                adapter->Release();
                break;
            }
            adapter->Release();
        }
        factory->Release();
    }

    h.storage_devices = wmiStorageNames();
    bool nvme = false, ssd = false, hdd = false;
    for (const auto& device : h.storage_devices) {
        std::string lower = device;
        std::transform(lower.begin(), lower.end(), lower.begin(), [](unsigned char c){ return static_cast<char>(std::tolower(c)); });
        if (lower.find("nvme") != std::string::npos) nvme = true;
        else if (lower.find("ssd") != std::string::npos) ssd = true;
        else hdd = true;
    }
    if (nvme) h.storage_summary = "NVMe";
    else if (ssd) h.storage_summary = "SATA SSD";
    else if (hdd) h.storage_summary = "HDD";
    else h.storage_summary = "Unknown";

    std::string stableSeed = regString(HKEY_LOCAL_MACHINE,
        L"SOFTWARE\\Microsoft\\Cryptography", L"MachineGuid");
    if (stableSeed.empty()) stableSeed = h.pc_name;
    uint64_t uuid = fnv1a(stableSeed);
    std::ostringstream hex;
    hex << std::hex << uuid;
    h.hardware_uuid = "hw-" + hex.str();

    h.spec_hash = "sha256:" + std::to_string(fnv1a(h.cpu_name + "|" + h.gpu_name + "|" +
                                                   std::to_string(h.ram_total_mb) + "|" + h.storage_summary));
    CoUninitialize();
    return h;
}
