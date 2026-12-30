#include "pack/pack_file.hpp"

#include <system_error>
#include <utility>

namespace vlx::engine
{
    static constexpr uint32_t k_magic = 0x4B584C56;
    static constexpr uint32_t k_formatVersion = 1;
    static constexpr uint64_t k_startBytes = sizeof(k_magic) + sizeof(k_formatVersion);
    static constexpr uint64_t k_endBytes = sizeof(PackPlace) + sizeof(uint64_t);

    PackWriter::PackWriter(const std::filesystem::path& path) : m_writer(path), m_size(k_startBytes)
    {
        m_writer.write(k_magic);
        m_writer.write(k_formatVersion);
    }

    void PackWriter::add(std::string name, std::span<const std::byte> bytes)
    {
        m_places.insert_or_assign(std::move(name), PackPlace{m_size, bytes.size()});
        m_writer.writeValues(bytes);
        m_size += bytes.size();
    }

    bool PackWriter::finish()
    {
        std::vector<std::byte> table;
        assets::BinaryWriter writer(table);
        writer.writeCount(m_places.size());

        for(const auto& [name, place] : m_places)
        {
            writer.writeText(name);
            writer.write(place);
        }

        writer.finish();

        const PackPlace place{m_size, table.size()};
        m_writer.writeValues(std::span<const std::byte>(table));
        m_writer.write(place);
        m_size += table.size() + k_endBytes;
        return m_writer.finish();
    }

    bool PackWriter::isGood() const
    {
        return m_writer.isGood();
    }

    uint64_t PackWriter::getSize() const
    {
        return m_size;
    }

    static std::vector<std::byte> readPlace(const std::filesystem::path& path, const PackPlace& place)
    {
        assets::BinaryReader reader(path);
        reader.skip(place.offset);
        return reader.readValues<std::byte>(place.size);
    }

    std::optional<PackFile> PackFile::open(const std::filesystem::path& path)
    {
        std::error_code error;
        const uint64_t size = std::filesystem::file_size(path, error);

        if(error || size < k_startBytes + k_endBytes)
            return std::nullopt;

        assets::BinaryReader file(path);

        if(file.read<uint32_t>() != k_magic || file.read<uint32_t>() != k_formatVersion)
            return std::nullopt;

        const uint64_t tableEnd = size - k_endBytes;
        file.skip(tableEnd - k_startBytes);
        const auto table = file.read<PackPlace>();

        if(!file.isGood() || table.offset > tableEnd || table.size != tableEnd - table.offset)
            return std::nullopt;

        const std::vector<std::byte> bytes = readPlace(path, table);
        assets::BinaryReader reader{std::span<const std::byte>(bytes)};

        PackFile pack;
        pack.m_path = path;

        const size_t count = reader.readCount(sizeof(PackPlace));

        for(size_t i = 0; i < count && reader.isGood(); ++i)
        {
            std::string name = reader.readText();
            const auto place = reader.read<PackPlace>();

            if(place.offset > table.offset || place.size > table.offset - place.offset)
                return std::nullopt;

            pack.m_places.emplace(std::move(name), place);
        }

        return reader.finish() ? std::optional(std::move(pack)) : std::nullopt;
    }

    std::optional<FilePlace> PackFile::find(std::string_view name) const
    {
        const auto found = m_places.find(name);
        return found != m_places.end() ? std::optional(FilePlace{m_path, found->second.offset, found->second.size}) : std::nullopt;
    }

    std::vector<std::byte> PackFile::read(std::string_view name) const
    {
        const auto found = m_places.find(name);
        return found != m_places.end() ? readPlace(m_path, found->second) : std::vector<std::byte>();
    }

    const PackPlaces& PackFile::getPlaces() const
    {
        return m_places;
    }
} //namespace vlx::engine
