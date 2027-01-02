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
#include <objbase.h>
#include <shellapi.h>
#include <shlobj_core.h>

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

    bool showInFolder(const std::filesystem::path& file)
    {
        const HRESULT com = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
        const std::filesystem::path path = std::filesystem::path(file).make_preferred();

        PIDLIST_ABSOLUTE item = nullptr;
        HRESULT result = SHParseDisplayName(path.c_str(), nullptr, &item, 0, nullptr);

        if(SUCCEEDED(result))
            result = SHOpenFolderAndSelectItems(item, 0, nullptr, 0);

        CoTaskMemFree(item);

        if(SUCCEEDED(com))
            CoUninitialize();

        if(FAILED(result))
            VLX_ERROR("Failed to show {} in its folder, error {:#x}", core::toUtf8(file), static_cast<unsigned long>(result));

        return SUCCEEDED(result);
    }
} //namespace vlx::platform
