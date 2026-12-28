#include "scanner.hpp"

#include <windows.h>
#include <dxgi1_6.h>
#include <wbemidl.h>
#include <comdef.h>
#include <winternl.h>

#include <sstream>
#include <iomanip>
#include <vector>

#pragma comment(lib, "wbemuuid.lib")

namespace {
std::string utf8(const wchar_t* text) {
    if (!text || !*text) return {};
    int size = WideCharToMultiByte(CP_UTF8, 0, text, -1, nullptr, 0, nullptr, nullptr);
    if (size <= 0) return {};
    std::string result(static_cast<size_t>(size - 1), '\0');
    WideCharToMultiByte(CP_UTF8, 0, text, -1, result.data(), size - 1, nullptr, nullptr);
    return result;
}

std::string registryString(HKEY root, const wchar_t* keyName, const wchar_t* valueName) {
    HKEY key = nullptr;
    wchar_t value[512] = {};
    DWORD size = sizeof(value);
    if (RegOpenKeyExW(root, keyName, 0, KEY_READ, &key) != ERROR_SUCCESS) return {};
    DWORD type = 0;
    LSTATUS status = RegQueryValueExW(key, valueName, nullptr, &type,
                                      reinterpret_cast<LPBYTE>(value), &size);
    RegCloseKey(key);
    if (status != ERROR_SUCCESS || (type != REG_SZ && type != REG_EXPAND_SZ)) return {};
    return utf8(value);
}

int wmiIntProperty(const wchar_t* query, const wchar_t* property) {
    HRESULT com = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    bool uninitialize = SUCCEEDED(com);
    IWbemLocator* locator = nullptr;
    IWbemServices* services = nullptr;
    IEnumWbemClassObject* enumerator = nullptr;
    int result = 0;

    if (SUCCEEDED(CoCreateInstance(CLSID_WbemLocator, nullptr, CLSCTX_INPROC_SERVER,
                                   IID_IWbemLocator, reinterpret_cast<void**>(&locator)))) {
        if (SUCCEEDED(locator->ConnectServer(_bstr_t(L"ROOT\\CIMV2"), nullptr, nullptr,
                                             nullptr, 0, nullptr, nullptr, &services))) {
            if (SUCCEEDED(services->ExecQuery(_bstr_t(L"WQL"), _bstr_t(query),
                WBEM_FLAG_FORWARD_ONLY | WBEM_FLAG_RETURN_IMMEDIATELY, nullptr, &enumerator))) {
                IWbemClassObject* object = nullptr;
                ULONG returned = 0;
                if (enumerator->Next(5000, 1, &object, &returned) == S_OK && returned) {
                    VARIANT value;
                    VariantInit(&value);
                    if (SUCCEEDED(object->Get(property, 0, &value, nullptr, nullptr))) {
                        if (value.vt == VT_I4) result = value.lVal;
                        if (value.vt == VT_UI4) result = static_cast<int>(value.ulVal);
                        if (value.vt == VT_BSTR) result = _wtoi(value.bstrVal);
                    }
                    VariantClear(&value);
                    object->Release();
                }
            }
            if (enumerator) enumerator->Release();
            services->Release();
        }
        locator->Release();
    }
    if (uninitialize) CoUninitialize();
    return result;
}

std::string osVersionString() {
    using RtlGetVersionFn = LONG(WINAPI*)(PRTL_OSVERSIONINFOW);
    HMODULE ntdll = GetModuleHandleW(L"ntdll.dll");
    if (!ntdll) return "Windows";
    auto rtlGetVersion = reinterpret_cast<RtlGetVersionFn>(
        GetProcAddress(ntdll, "RtlGetVersion"));
    if (!rtlGetVersion) return "Windows";

    RTL_OSVERSIONINFOW info{};
    info.dwOSVersionInfoSize = sizeof(info);
    if (rtlGetVersion(&info) != 0) return "Windows";

    std::ostringstream out;
    out << "Windows " << info.dwMajorVersion << "." << info.dwMinorVersion
        << "." << info.dwBuildNumber;
    return out.str();
}
}

ScanHardware scanHardware() {
    ScanHardware result;

    wchar_t computerName[256] = {};
    DWORD computerNameSize = static_cast<DWORD>(sizeof(computerName) / sizeof(wchar_t));
    if (GetComputerNameW(computerName, &computerNameSize))
        result.pc_name = utf8(computerName);
    else
        result.pc_name = "Unknown PC";

    result.cpu_model = registryString(
        HKEY_LOCAL_MACHINE,
        L"HARDWARE\\DESCRIPTION\\System\\CentralProcessor\\0",
        L"ProcessorNameString");
    if (result.cpu_model.empty()) result.cpu_model = "Unknown CPU";

    SYSTEM_INFO systemInfo{};
    GetSystemInfo(&systemInfo);
    result.cpu_threads = static_cast<int>(systemInfo.dwNumberOfProcessors);
    result.cpu_cores = wmiIntProperty(
        L"SELECT NumberOfCores FROM Win32_Processor", L"NumberOfCores");
    if (result.cpu_cores <= 0) result.cpu_cores = result.cpu_threads;

    MEMORYSTATUSEX memory{};
    memory.dwLength = sizeof(memory);
    if (GlobalMemoryStatusEx(&memory)) {
        result.ram_gb = static_cast<double>(memory.ullTotalPhys) / 1073741824.0;
        result.ram_available_gb =
            static_cast<double>(memory.ullAvailPhys) / 1073741824.0;
    }

    IDXGIFactory1* factory = nullptr;
    if (SUCCEEDED(CreateDXGIFactory1(IID_PPV_ARGS(&factory)))) {
        IDXGIAdapter1* adapter = nullptr;
        for (UINT index = 0; factory->EnumAdapters1(index, &adapter) != DXGI_ERROR_NOT_FOUND; ++index) {
            if (!adapter) continue;
            DXGI_ADAPTER_DESC1 description{};
            if (SUCCEEDED(adapter->GetDesc1(&description)) &&
                !(description.Flags & DXGI_ADAPTER_FLAG_SOFTWARE)) {
                result.gpu_model = utf8(description.Description);
                result.gpu_vram_gb =
                    static_cast<double>(description.DedicatedVideoMemory) / 1073741824.0;
                adapter->Release();
                break;
            }
            adapter->Release();
        }
        factory->Release();
    }
    if (result.gpu_model.empty()) result.gpu_model = "Unknown GPU";

    ULARGE_INTEGER available{}, total{}, free{};
    char systemDirectory[MAX_PATH] = {};
    if (GetSystemDirectoryA(systemDirectory, MAX_PATH) && systemDirectory[0]) {
        char drive[] = {systemDirectory[0], ':', '\\', '\0'};
        if (GetDiskFreeSpaceExA(drive, &available, &total, &free)) {
            result.disk_free_gb =
                static_cast<double>(available.QuadPart) / 1073741824.0;
            result.disk_total_gb =
                static_cast<double>(total.QuadPart) / 1073741824.0;
        }
    }

    result.os_version = osVersionString();
    return result;
}
