#ifndef VLX_GPU_PIPELINE_FILE_HPP
#define VLX_GPU_PIPELINE_FILE_HPP

#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <span>
#include <string_view>
#include <vector>

namespace vlx::gpu
{
    struct GraphicsDriver
    {
        uint32_t vendor{0};
        uint32_t card{0};
        uint32_t version{0};
        std::array<uint8_t, 16> cacheId{};

        bool operator==(const GraphicsDriver&) const = default;
    };

    class PipelineFile
    {
    public:
        static constexpr std::string_view k_extension = ".pipelines";
        static constexpr uint64_t k_largestSize = 64 * 1024 * 1024;

        PipelineFile(const std::filesystem::path& folder, const GraphicsDriver& driver);

        std::vector<std::byte> read() const;
        bool write(std::span<const std::byte> data) const;

        const std::filesystem::path& getPath() const;

    private:
        struct Header
        {
            uint32_t mark{0};
            uint32_t version{0};
            GraphicsDriver driver;
            uint32_t padding{0};
            uint64_t size{0};
            uint64_t checksum{0};
        };

        static_assert(sizeof(Header) == 56, "The header is written to the file as it is");

        static constexpr uint32_t k_mark = 0x50584c56;
        static constexpr uint32_t k_version = 1;

        static uint64_t makeChecksum(std::span<const std::byte> data);

        std::filesystem::path m_path;
        GraphicsDriver m_driver;
    };
} //namespace vlx::gpu

#endif //VLX_GPU_PIPELINE_FILE_HPP
