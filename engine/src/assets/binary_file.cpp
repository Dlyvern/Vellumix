#include "assets/binary_file.hpp"

#include "engine/assets/asset_id.hpp"

#include <algorithm>
#include <bit>
#include <chrono>
#include <cstring>
#include <system_error>

namespace vlx::engine::assets
{
    namespace
    {
        constexpr std::string_view k_temporaryExtension = ".tmp";
    } //namespace

    uint64_t addToChecksum(uint64_t checksum, const void* data, size_t size)
    {
        constexpr uint64_t k_multiplier = 0x517CC1B727220A95ull;
        const std::byte* bytes = static_cast<const std::byte*>(data);

        while(size > 0)
        {
            const size_t step = std::min(size, sizeof(uint64_t));

            uint64_t word = 0;
            std::memcpy(&word, bytes, step);

            checksum = (std::rotl(checksum, 5) ^ word) * k_multiplier;
            bytes += step;
            size -= step;
        }

        return checksum;
    }

    std::optional<FileStamp> readFileStamp(const std::filesystem::path& path)
    {
        std::error_code sizeError;
        std::error_code timeError;

        FileStamp stamp;
        stamp.size = std::filesystem::file_size(path, sizeError);
        stamp.time = std::filesystem::last_write_time(path, timeError).time_since_epoch().count();

        if(sizeError || timeError)
            return std::nullopt;

        return stamp;
    }

    size_t removeOutdatedFiles(const std::filesystem::path& directory, const std::function<bool(const std::filesystem::path&)>& isOutdated)
    {
        constexpr std::chrono::hours k_abandonedAge{1};

        std::vector<std::filesystem::path> outdated;
        std::error_code error;

        for(std::filesystem::directory_iterator file(directory, error), end; !error && file != end; file.increment(error))
        {
            const std::filesystem::path& path = file->path();

            if(path.extension() != k_temporaryExtension)
            {
                if(isOutdated(path))
                    outdated.push_back(path);

                continue;
            }

            std::error_code timeError;
            const std::filesystem::file_time_type written = std::filesystem::last_write_time(path, timeError);

            if(!timeError && std::filesystem::file_time_type::clock::now() - written > k_abandonedAge)
                outdated.push_back(path);
        }

        size_t removed = 0;

        for(const std::filesystem::path& path : outdated)
            removed += std::filesystem::remove(path, error);

        return removed;
    }

    BinaryWriter::BinaryWriter(const std::filesystem::path& path) : m_path(path), m_temporary(path)
    {
        m_temporary += "." + AssetId::generate().toString();
        m_temporary += k_temporaryExtension;

        std::error_code error;
        std::filesystem::create_directories(path.parent_path(), error);

        m_stream.open(m_temporary, std::ios::binary);
    }

    BinaryWriter::BinaryWriter(std::vector<std::byte>& bytes) : m_bytes(&bytes)
    {

    }

    BinaryWriter::~BinaryWriter()
    {
        if(m_finished || m_bytes)
            return;

        m_stream.close();

        std::error_code error;
        std::filesystem::remove(m_temporary, error);
    }

    void BinaryWriter::writeCount(size_t count)
    {
        write(static_cast<uint64_t>(count));
    }

    void BinaryWriter::writeText(std::string_view text)
    {
        writeArray(std::span<const char>(text));
    }

    void BinaryWriter::writeChecksum()
    {
        const uint64_t checksum = m_checksum;
        write(checksum);
    }

    bool BinaryWriter::isGood() const
    {
        return m_bytes || m_stream.good();
    }

    bool BinaryWriter::finish()
    {
        writeChecksum();

        if(m_bytes)
            return true;

        m_stream.close();

        if(m_stream.fail())
            return false;

        std::error_code error;
        std::filesystem::rename(m_temporary, m_path, error);

        m_finished = !error;
        return m_finished;
    }

    void BinaryWriter::writeBytes(const void* data, size_t size)
    {
        if(size == 0)
            return;

        m_checksum = addToChecksum(m_checksum, data, size);

        if(m_bytes)
        {
            const auto* bytes = static_cast<const std::byte*>(data);
            m_bytes->insert(m_bytes->end(), bytes, bytes + size);
            return;
        }

        m_stream.write(static_cast<const char*>(data), static_cast<std::streamsize>(size));
    }

    BinaryReader::BinaryReader(const std::filesystem::path& path) : m_stream(path, std::ios::binary)
    {
        std::error_code error;
        const uintmax_t size = std::filesystem::file_size(path, error);

        m_good = m_stream.is_open() && !error;
        m_size = m_good ? size : 0;
        m_remaining = m_size;
    }

    BinaryReader::BinaryReader(std::span<const std::byte> bytes) : m_bytes(bytes), m_size(bytes.size()), m_remaining(bytes.size()), m_good(true)
    {

    }

    size_t BinaryReader::readCount(size_t elementSize)
    {
        const uint64_t count = read<uint64_t>();

        if(count > m_remaining / elementSize)
        {
            m_good = false;
            return 0;
        }

        return static_cast<size_t>(count);
    }

    std::string BinaryReader::readText()
    {
        const std::vector<char> text = readArray<char>();
        return {text.begin(), text.end()};
    }

    bool BinaryReader::readChecksum()
    {
        const uint64_t checksum = m_checksum;
        return read<uint64_t>() == checksum && m_good;
    }

    void BinaryReader::skip(uint64_t size)
    {
        if(!m_good)
            return;

        if(size > m_remaining || (!m_bytes && !m_stream.seekg(static_cast<std::streamoff>(size), std::ios::cur)))
        {
            m_good = false;
            return;
        }

        m_remaining -= size;
    }

    bool BinaryReader::isGood() const
    {
        return m_good;
    }

    float BinaryReader::getReadShare() const
    {
        return m_size > 0 ? static_cast<float>(static_cast<double>(m_size - m_remaining) / static_cast<double>(m_size)) : 1.0f;
    }

    uint64_t BinaryReader::getPosition() const
    {
        return m_size - m_remaining;
    }

    bool BinaryReader::finish()
    {
        return readChecksum() && m_remaining == 0;
    }

    void BinaryReader::readBytes(void* data, size_t size)
    {
        if(!m_good || size == 0)
            return;

        if(size > m_remaining || !copyNext(data, size))
        {
            m_good = false;
            return;
        }

        m_checksum = addToChecksum(m_checksum, data, size);
        m_remaining -= size;
    }

    bool BinaryReader::copyNext(void* data, size_t size)
    {
        if(!m_bytes)
            return static_cast<bool>(m_stream.read(static_cast<char*>(data), static_cast<std::streamsize>(size)));

        std::memcpy(data, m_bytes->data() + (m_size - m_remaining), size);
        return true;
    }
} //namespace vlx::engine::assets
