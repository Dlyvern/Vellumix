#include "vellumix/platform/shared_library.hpp"

#include "vellumix/core/log.hpp"
#include "vellumix/core/path.hpp"

#include <dlfcn.h>

namespace vlx::platform
{
    std::unique_ptr<SharedLibrary> SharedLibrary::load(const std::filesystem::path& file)
    {
        const std::filesystem::path fullPath = std::filesystem::absolute(file);
        void* const handle = dlopen(fullPath.c_str(), RTLD_NOW | RTLD_LOCAL);

        if(!handle)
        {
            VLX_ERROR("Failed to load {}: {}", core::toUtf8(fullPath), dlerror());
            return nullptr;
        }

        return std::unique_ptr<SharedLibrary>(new SharedLibrary(handle));
    }

    std::filesystem::path SharedLibrary::getFileName(std::string_view name)
    {
        std::filesystem::path file = "lib";
        file += core::fromUtf8(name);
        file += ".so";
        return file;
    }

    SharedLibrary::SharedLibrary(void* handle) : m_handle(handle)
    {

    }

    SharedLibrary::~SharedLibrary()
    {
        dlclose(m_handle);
    }

    void* SharedLibrary::findAddress(const char* name) const
    {
        return dlsym(m_handle, name);
    }
} //namespace vlx::platform
