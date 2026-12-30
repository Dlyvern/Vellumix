#include "system_info.hpp"

#include "vellumix/core/path.hpp"
#include "vellumix/platform/process.hpp"

#ifndef NOMINMAX
#define NOMINMAX
#endif

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif

#include <windows.h>
#include <objbase.h>
#include <shlobj.h>

#include <array>
#include <cstddef>
#include <cstdlib>
#include <format>
#include <string_view>

namespace vlx::platform
{
    namespace
    {
        constexpr unsigned long k_firstWindows11Build = 22000;

        std::string readRegistry(const wchar_t* key, const wchar_t* name)
        {
            std::array<wchar_t, 256> text{};
            DWORD size = sizeof(text);

            if(RegGetValueW(HKEY_LOCAL_MACHINE, key, name, RRF_RT_REG_SZ, nullptr, text.data(), &size) != ERROR_SUCCESS)
                return {};

            std::string result = core::toUtf8(text.data());

            while(!result.empty() && result.back() == ' ')
                result.pop_back();

            return result;
        }
    } //namespace

    std::string getSystemName()
    {
        const std::string build = readRegistry(L"SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion", L"CurrentBuildNumber");

        if(build.empty())
            return "Windows";

        return std::format("Windows {} (build {})", std::strtoul(build.c_str(), nullptr, 10) >= k_firstWindows11Build ? 11 : 10, build);
    }

    std::string getProcessorName()
    {
        return readRegistry(L"HARDWARE\\DESCRIPTION\\System\\CentralProcessor\\0", L"ProcessorNameString");
    }

    uint64_t getSystemMemory()
    {
        MEMORYSTATUSEX status{};
        status.dwLength = sizeof(status);

        return GlobalMemoryStatusEx(&status) ? status.ullTotalPhys : 0;
    }

    std::filesystem::path getHomeDirectory()
    {
        PWSTR text = nullptr;
        std::filesystem::path directory;

        if(SUCCEEDED(SHGetKnownFolderPath(FOLDERID_Profile, KF_FLAG_DEFAULT, nullptr, &text)))
            directory = text;

        CoTaskMemFree(text);

        return directory;
    }

    std::filesystem::path getExecutablePath()
    {
        std::wstring path(MAX_PATH, L'\0');

        while(true)
        {
            const DWORD size = GetModuleFileNameW(nullptr, path.data(), static_cast<DWORD>(path.size()));

            if(size < path.size())
            {
                path.resize(size);
                return path;
            }

            path.resize(path.size() * 2);
        }
    }

    std::chrono::system_clock::time_point getBuildTime()
    {
        const auto* const image = reinterpret_cast<const std::byte*>(GetModuleHandleW(nullptr));
        const auto* const dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(image);
        const auto* const header = reinterpret_cast<const IMAGE_NT_HEADERS*>(image + dos->e_lfanew);

        return std::chrono::system_clock::time_point(std::chrono::seconds(header->FileHeader.TimeDateStamp));
    }

    uint32_t getProcessId()
    {
        return GetCurrentProcessId();
    }

    uint64_t getThreadId()
    {
        return GetCurrentThreadId();
    }

    std::chrono::seconds getUtcOffset()
    {
        TIME_ZONE_INFORMATION zone{};
        const DWORD season = GetTimeZoneInformation(&zone);

        LONG minutes = zone.Bias;

        if(season == TIME_ZONE_ID_STANDARD)
            minutes += zone.StandardBias;
        else if(season == TIME_ZONE_ID_DAYLIGHT)
            minutes += zone.DaylightBias;

        return -std::chrono::minutes(minutes);
    }
} //namespace vlx::platform
