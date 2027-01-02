#include "vellumix/platform/build_tools.hpp"

#ifndef NOMINMAX
#define NOMINMAX
#endif

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif

#include <windows.h>

#include <string>
#include <system_error>

namespace vlx::platform
{
    static std::wstring readVariable(const wchar_t* name)
    {
        std::wstring value(GetEnvironmentVariableW(name, nullptr, 0), L'\0');
        value.resize(GetEnvironmentVariableW(name, value.data(), static_cast<DWORD>(value.size())));
        return value;
    }

    static std::filesystem::path findInPath(const wchar_t* program)
    {
        const std::wstring folders = readVariable(L"PATH");

        if(folders.empty())
            return {};

        std::wstring file(SearchPathW(folders.c_str(), program, nullptr, 0, nullptr, nullptr), L'\0');
        file.resize(SearchPathW(folders.c_str(), program, nullptr, static_cast<DWORD>(file.size()), file.data(), nullptr));
        return file;
    }

    static std::filesystem::path findInVisualStudio(const std::filesystem::path& programs)
    {
        const std::filesystem::path place = "Common7/IDE/CommonExtensions/Microsoft/CMake/CMake/bin/cmake.exe";

        std::filesystem::path newest;
        std::filesystem::file_time_type newestTime;
        std::error_code error;

        for(const auto& version : std::filesystem::directory_iterator(programs / "Microsoft Visual Studio", error))
        {
            for(const auto& edition : std::filesystem::directory_iterator(version.path(), error))
            {
                const std::filesystem::path file = edition.path() / place;
                const std::filesystem::file_time_type time = std::filesystem::last_write_time(file, error);

                if(error || (!newest.empty() && time <= newestTime))
                    continue;

                newest = file;
                newestTime = time;
            }
        }

        return newest;
    }

    std::filesystem::path findCMake()
    {
        if(const std::filesystem::path file = findInPath(L"cmake.exe"); !file.empty())
            return file;

        const std::filesystem::path programs = readVariable(L"ProgramFiles");
        const std::filesystem::path installed = programs / "CMake/bin/cmake.exe";
        std::error_code error;

        return std::filesystem::is_regular_file(installed, error) ? installed : findInVisualStudio(programs);
    }

    std::filesystem::path findVsCode()
    {
        const std::filesystem::path places[]
        {
            std::filesystem::path(readVariable(L"LOCALAPPDATA")) / "Programs/Microsoft VS Code/Code.exe",
            std::filesystem::path(readVariable(L"ProgramFiles")) / "Microsoft VS Code/Code.exe",
            findInPath(L"code.cmd").parent_path().parent_path() / "Code.exe"
        };

        for(const std::filesystem::path& place : places)
        {
            std::error_code error;

            if(place.is_absolute() && std::filesystem::is_regular_file(place, error))
                return place;
        }

        return {};
    }
} //namespace vlx::platform
