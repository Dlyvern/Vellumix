#include "vellumix/platform/open_folder.hpp"

#include "vellumix/core/log.hpp"
#include "vellumix/core/path.hpp"

#ifndef NOMINMAX
#define NOMINMAX
#endif

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif

#include <windows.h>
#include <shellapi.h>

#include <cstdint>
#include <system_error>

namespace vlx::platform
{
    bool openFolder(const std::filesystem::path& folder)
    {
        constexpr intptr_t k_lastErrorCode = 32;

        std::error_code error;

        if(!std::filesystem::is_directory(folder, error))
        {
            VLX_WARN("There is no folder {}", core::toUtf8(folder));
            return false;
        }

        const intptr_t result = reinterpret_cast<intptr_t>(ShellExecuteW(nullptr, L"open", folder.c_str(), nullptr, nullptr, SW_SHOWNORMAL));

        if(result <= k_lastErrorCode)
        {
            VLX_ERROR("Failed to open the folder {}, error {}", core::toUtf8(folder), result);
            return false;
        }

        return true;
    }
} //namespace vlx::platform
