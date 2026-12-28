#ifndef VLX_PLATFORM_RAW_FILE_HPP
#define VLX_PLATFORM_RAW_FILE_HPP

#include <cstdint>
#include <filesystem>
#include <string_view>

namespace vlx::platform
{
    class RawFile
    {
    public:
        RawFile() = default;
        ~RawFile();
        RawFile(const RawFile&) = delete;
        RawFile& operator=(const RawFile&) = delete;

        bool create(const std::filesystem::path& path);
        bool isOpen() const;

        void writeAt(uint64_t offset, std::string_view text);

    private:
        static constexpr intptr_t k_closed = -1;

        intptr_t m_file{k_closed};
    };
} //namespace vlx::platform

#endif //VLX_PLATFORM_RAW_FILE_HPP
