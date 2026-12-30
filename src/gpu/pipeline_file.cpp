#include "pipeline_file.hpp"

#include "vellumix/core/hash.hpp"
#include "vellumix/core/log.hpp"
#include "vellumix/core/path.hpp"

#include <algorithm>
#include <cstring>
#include <format>
#include <fstream>
#include <system_error>

namespace vlx::gpu
{
    PipelineFile::PipelineFile(const std::filesystem::path& folder, const GraphicsDriver& driver)
        : m_path(folder / std::format("{:04x}-{:04x}{}", driver.vendor, driver.card, k_extension)), m_driver(driver)
    {

    }

    std::vector<std::byte> PipelineFile::read() const
    {
        std::ifstream file(m_path, std::ios::binary | std::ios::ate);

        if(!file)
            return {};

        const auto fileSize = static_cast<uint64_t>(file.tellg());
        file.seekg(0);

        Header header;

        if(!file.read(reinterpret_cast<char*>(&header), sizeof(header)) || header.mark != k_mark || header.version != k_version || header.size != fileSize - sizeof(header))
        {
            VLX_WARN("The saved pipelines are damaged or from another version of Vellumix, they are made again: {}", core::toUtf8(m_path));
            return {};
        }

        if(header.driver != m_driver)
        {
            VLX_INFO("The graphics driver has changed, the saved pipelines are made again");
            return {};
        }

        if(header.size > k_largestSize)
        {
            VLX_INFO("The file with the saved pipelines has become too big, it starts again");
            return {};
        }

        std::vector<std::byte> data(header.size);

        if(!file.read(reinterpret_cast<char*>(data.data()), static_cast<std::streamsize>(data.size())) || makeChecksum(data) != header.checksum)
        {
            VLX_WARN("The saved pipelines are damaged, they are made again: {}", core::toUtf8(m_path));
            return {};
        }

        return data;
    }

    bool PipelineFile::write(std::span<const std::byte> data) const
    {
        std::filesystem::path temporary = m_path;
        temporary += ".tmp";

        std::error_code error;
        std::filesystem::create_directories(m_path.parent_path(), error);

        const Header header{.mark = k_mark, .version = k_version, .driver = m_driver, .size = data.size(), .checksum = makeChecksum(data)};

        std::ofstream file(temporary, std::ios::binary);
        file.write(reinterpret_cast<const char*>(&header), sizeof(header));
        file.write(reinterpret_cast<const char*>(data.data()), static_cast<std::streamsize>(data.size()));
        file.close();

        const bool isWritten = !file.fail();

        if(isWritten)
            std::filesystem::rename(temporary, m_path, error);

        if(isWritten && !error)
            return true;

        VLX_WARN("Failed to save the pipelines: {}", core::toUtf8(m_path));
        std::filesystem::remove(temporary, error);
        return false;
    }

    const std::filesystem::path& PipelineFile::getPath() const
    {
        return m_path;
    }

    uint64_t PipelineFile::makeChecksum(std::span<const std::byte> data)
    {
        core::Hash hash;
        hash.add(data.size());

        for(size_t i = 0; i < data.size(); i += sizeof(uint64_t))
        {
            uint64_t word{0};
            std::memcpy(&word, data.data() + i, std::min(sizeof(word), data.size() - i));
            hash.add(word);
        }

        return hash.get();
    }
} //namespace vlx::gpu
