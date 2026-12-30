#ifndef VLX_PLATFORM_SHARED_LIBRARY_HPP
#define VLX_PLATFORM_SHARED_LIBRARY_HPP

#include <filesystem>
#include <memory>
#include <string_view>

namespace vlx::platform
{
    class SharedLibrary
    {
    public:
        static std::unique_ptr<SharedLibrary> load(const std::filesystem::path& file);
        static std::filesystem::path getFileName(std::string_view name);

        ~SharedLibrary();
        SharedLibrary(const SharedLibrary&) = delete;
        SharedLibrary& operator=(const SharedLibrary&) = delete;

        template<typename Function>
        Function* find(const char* name) const
        {
            return reinterpret_cast<Function*>(findAddress(name));
        }

    private:
        explicit SharedLibrary(void* handle);
        void* findAddress(const char* name) const;

        void* m_handle;
    };
} //namespace vlx::platform

#endif //VLX_PLATFORM_SHARED_LIBRARY_HPP
