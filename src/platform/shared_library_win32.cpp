#include "vellumix/platform/shared_library.hpp"

#include "vellumix/core/log.hpp"
#include "vellumix/core/path.hpp"

#ifndef NOMINMAX
#define NOMINMAX
#endif

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif

#include <windows.h>

#include <system_error>

namespace vlx::platform
{
    std::unique_ptr<SharedLibrary> SharedLibrary::load(const std::filesystem::path& file)
    {
        const std::filesystem::path fullPath = std::filesystem::absolute(file).make_preferred();

        DWORD previousMode = 0;
        SetThreadErrorMode(SEM_FAILCRITICALERRORS, &previousMode);
        const HMODULE handle = LoadLibraryExW(fullPath.c_str(), nullptr, LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR | LOAD_LIBRARY_SEARCH_DEFAULT_DIRS);
        const DWORD error = GetLastError();
        SetThreadErrorMode(previousMode, nullptr);

        if(!handle)
        {
            VLX_ERROR("Failed to load {}: {}", core::toUtf8(fullPath), std::system_category().message(static_cast<int>(error)));
            return nullptr;
        }

        return std::unique_ptr<SharedLibrary>(new SharedLibrary(handle));
    }

    std::filesystem::path SharedLibrary::getFileName(std::string_view name)
    {
        std::filesystem::path file = core::fromUtf8(name);
        file += ".dll";
        return file;
    }

    SharedLibrary::SharedLibrary(void* handle) : m_handle(handle)
    {

    }

    SharedLibrary::~SharedLibrary()
    {
        FreeLibrary(static_cast<HMODULE>(m_handle));
    }

    void* SharedLibrary::findAddress(const char* name) const
    {
        return reinterpret_cast<void*>(GetProcAddress(static_cast<HMODULE>(m_handle), name));
    }
} //namespace vlx::platform
