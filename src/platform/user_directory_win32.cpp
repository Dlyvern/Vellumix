#include "vellumix/platform/user_directory.hpp"

#include "vellumix/core/log.hpp"

#ifndef NOMINMAX
#define NOMINMAX
#endif

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif

#include <windows.h>
#include <objbase.h>
#include <shlobj.h>

namespace vlx::platform
{
    std::filesystem::path getUserConfigDirectory()
    {
        PWSTR text = nullptr;
        const HRESULT result = SHGetKnownFolderPath(FOLDERID_RoamingAppData, KF_FLAG_DEFAULT, nullptr, &text);

        std::filesystem::path directory;

        if(SUCCEEDED(result))
            directory = text;
        else
            VLX_ERROR("Failed to find the user config directory, error {:#x}", static_cast<unsigned long>(result));

        CoTaskMemFree(text);

        return directory;
    }
} //namespace vlx::platform
