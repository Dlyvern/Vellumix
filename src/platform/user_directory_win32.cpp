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
    namespace
    {
        std::filesystem::path findKnownFolder(const KNOWNFOLDERID& id, const char* name)
        {
            PWSTR text = nullptr;
            const HRESULT result = SHGetKnownFolderPath(id, KF_FLAG_DEFAULT, nullptr, &text);

            std::filesystem::path directory;

            if(SUCCEEDED(result))
                directory = text;
            else
                VLX_ERROR("Failed to find the {} directory, error {:#x}", name, static_cast<unsigned long>(result));

            CoTaskMemFree(text);

            return directory;
        }
    } //namespace

    std::filesystem::path getUserConfigDirectory()
    {
        return findKnownFolder(FOLDERID_RoamingAppData, "user config");
    }

    std::filesystem::path getUserLogDirectory()
    {
        return findKnownFolder(FOLDERID_LocalAppData, "user log");
    }

    std::filesystem::path getUserCacheDirectory()
    {
        return findKnownFolder(FOLDERID_LocalAppData, "user cache");
    }
} //namespace vlx::platform
