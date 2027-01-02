#include "probe_file.hpp"

#include "assets/binary_file.hpp"
#include "pack/pack_file.hpp"
#include "probe_faces.hpp"

#include "vellumix/core/log.hpp"
#include "vellumix/core/path.hpp"

#include <chrono>
#include <cmath>
#include <format>
#include <memory>
#include <string>
#include <system_error>
#include <thread>
#include <utility>

namespace vlx::engine
{
    namespace
    {
        constexpr uint32_t k_indexMagic = 0x49584C56;
        constexpr uint32_t k_photoMagic = 0x50584C56;
        constexpr uint32_t k_lightMagic = 0x4C584C56;
        constexpr uint32_t k_fillMagic = 0x46584C56;
        constexpr uint32_t k_formatVersion = 1;
        constexpr uint32_t k_indexVersion = 2;
        constexpr uint32_t k_indexVersionWithoutCells = 1;
        constexpr std::string_view k_folder = "probes";
        constexpr std::string_view k_indexName = "index.vlxprobes";
        constexpr std::string_view k_fillName = "fill.vlxprobes";
        constexpr std::string_view k_photoExtension = ".vlxphotos";
        constexpr std::string_view k_lightExtension = ".vlxlight";

        struct IndexEntry
        {
            ProbeBlock block;
            ProbeIndex::Block content;
        };

        struct FillEntry
        {
            ProbeBlock block;
            ProbePlaces places;
        };

        struct PhotoEntry
        {
            uint32_t place{0};
            math::Vec3 position{0.0f};
            uint32_t wordCount{0};
        };

        struct LightEntry
        {
            uint32_t place{0};
            math::Vec3 position{0.0f};
        };

        static_assert(sizeof(IndexEntry) == 160 && sizeof(FillEntry) == 80 && sizeof(PhotoEntry) == 20 && sizeof(LightEntry) == 16 && sizeof(SceneLook::Object) == 32 && sizeof(ProbeLighting) == 88, "The files changed, raise k_formatVersion or k_indexVersion");

        void writeKind(assets::BinaryWriter& writer, uint32_t magic, const ProbeKind& kind, uint32_t version = k_formatVersion)
        {
            writer.write(magic);
            writer.write(version);
            writer.write(kind.spacing);
            writer.write(kind.detail);
            writer.write(kind.modelDetail);
        }

        ProbeKind readKind(assets::BinaryReader& reader)
        {
            ProbeKind kind;
            kind.spacing = reader.read<float>();
            kind.detail = reader.read<uint32_t>();
            kind.modelDetail = reader.read<DetailLevel>();
            return kind;
        }

        std::optional<ProbeKind> readKind(assets::BinaryReader& reader, uint32_t magic)
        {
            if(reader.read<uint32_t>() != magic || reader.read<uint32_t>() != k_formatVersion)
                return std::nullopt;

            return readKind(reader);
        }

        std::optional<ProbeFile::Places> readPhotos(assets::BinaryReader reader, const ProbeKind& kind, const ProbeBlock& block)
        {
            if(readKind(reader, k_photoMagic) != kind || reader.read<ProbeBlock>() != block)
                return std::nullopt;

            const std::vector<PhotoEntry> entries = reader.readArray<PhotoEntry>();
            const size_t texels = size_t(k_probeFacesX) * k_probeFacesY * kind.detail * kind.detail;

            ProbeFile::Places places;
            places.reserve(entries.size());

            for(const PhotoEntry& entry : entries)
            {
                if(entry.place >= ProbeBlock::k_placeCount || (entry.wordCount != texels * 2 && entry.wordCount != texels * 3))
                    return std::nullopt;

                auto words = std::make_shared<const std::vector<uint32_t>>(reader.readValues<uint32_t>(entry.wordCount));

                if(!reader.isGood())
                    return std::nullopt;

                places.push_back({.cell = block.getCell(entry.place), .position = entry.position, .words = std::move(words)});
            }

            return reader.finish() ? std::optional(std::move(places)) : std::nullopt;
        }

        std::optional<ProbeFile::Places> readLights(assets::BinaryReader reader, const ProbeKind& kind, const ProbeBlock& block)
        {
            if(readKind(reader, k_lightMagic) != kind || reader.read<ProbeBlock>() != block)
                return std::nullopt;

            const auto lighting = reader.read<ProbeLighting>();
            const std::vector<LightEntry> entries = reader.readArray<LightEntry>();

            ProbeFile::Places places;
            places.reserve(entries.size());

            for(const LightEntry& entry : entries)
            {
                if(entry.place >= ProbeBlock::k_placeCount)
                    return std::nullopt;

                auto light = std::make_shared<ProbeLight>();
                light->lighting = lighting;
                light->words = reader.read<decltype(ProbeLight::words)>();

                places.push_back({.cell = block.getCell(entry.place), .position = entry.position, .light = std::move(light)});
            }

            return reader.finish() ? std::optional(std::move(places)) : std::nullopt;
        }

        std::string getPackName(const std::filesystem::path& file)
        {
            return core::toUtf8(file.generic_u8string());
        }

        template<typename Write>
        std::optional<uint64_t> writeFile(const std::filesystem::path& path, Write&& write)
        {
            constexpr int k_attempts = 8;
            constexpr std::chrono::milliseconds k_pause{25};

            for(int attempt = 0; attempt < k_attempts; ++attempt)
            {
                if(attempt > 0)
                    std::this_thread::sleep_for(k_pause);

                assets::BinaryWriter writer(path);
                write(writer);

                if(!writer.finish())
                    continue;

                std::error_code error;
                const uintmax_t size = std::filesystem::file_size(path, error);
                return error ? 0 : size;
            }

            return std::nullopt;
        }
    } //namespace

    struct ProbeFile::CellEntry
    {
        CellPlace place;
        uint32_t wasSeen{0};
    };

    ProbeFile::ProbeFile(const std::filesystem::path& cacheDirectory, assets::AssetId scene) : m_folder(cacheDirectory / k_folder / scene.toString())
    {

    }

    ProbeFile::ProbeFile(std::shared_ptr<const PackFile> pack, assets::AssetId scene) : m_pack(std::move(pack)), m_folder(std::filesystem::path(k_folder) / scene.toString())
    {

    }

    bool ProbeFile::writeIndex(const ProbeIndex& index) const
    {
        std::vector<IndexEntry> entries;
        entries.reserve(index.getBlocks().size());

        for(const auto& [block, content] : index.getBlocks())
            entries.push_back({block, content});

        return writeFile(getIndexPath(), [&](assets::BinaryWriter& writer)
        {
            writeKind(writer, k_indexMagic, index.getKind(), k_indexVersion);
            writeWorld(writer, index.getScene());
            writer.writeArray(std::span<const IndexEntry>(entries));
        }).has_value();
    }

    void ProbeFile::writeWorld(assets::BinaryWriter& writer, const WorldLook& world)
    {
        static_assert(sizeof(CellEntry) == 12, "The file changed, raise k_indexVersion");

        std::vector<CellEntry> entries;
        entries.reserve(world.getCells().size());

        for(const auto& [place, look] : world.getCells())
            entries.push_back({place, look ? 1u : 0u});

        writer.writeArray(world.getAlways().getObjects());
        writer.writeArray(std::span<const CellEntry>(entries));

        for(const auto& [place, look] : world.getCells())
        {
            if(look)
                writer.writeArray(look->getObjects());
        }
    }

    WorldLook ProbeFile::readWorld(assets::BinaryReader& reader, bool hasCells)
    {
        WorldLook world(SceneLook(reader.readArray<SceneLook::Object>()));

        if(!hasCells)
            return world;

        for(const CellEntry& entry : reader.readArray<CellEntry>())
            world.setCell(entry.place, entry.wasSeen != 0 ? std::optional(SceneLook(reader.readArray<SceneLook::Object>())) : std::nullopt);

        return world;
    }

    std::optional<ProbeIndex> ProbeFile::readIndex() const
    {
        std::error_code error;
        const std::vector<std::byte> packed = m_pack ? m_pack->read(getPackName(getIndexPath())) : std::vector<std::byte>();

        if(m_pack ? packed.empty() : !std::filesystem::exists(getIndexPath(), error))
            return std::nullopt;

        assets::BinaryReader reader = m_pack ? assets::BinaryReader(packed) : assets::BinaryReader(getIndexPath());
        const bool isIndex = reader.read<uint32_t>() == k_indexMagic;
        const auto version = reader.read<uint32_t>();

        if(isIndex && (version == k_indexVersion || version == k_indexVersionWithoutCells))
        {
            const ProbeKind kind = readKind(reader);
            ProbeIndex index(kind, readWorld(reader, version == k_indexVersion));

            for(const IndexEntry& entry : reader.readArray<IndexEntry>())
                index.set(entry.block, entry.content);

            if(reader.finish())
                return index;
        }

        VLX_WARN("The saved light probes can not be used, they look again: {}", core::toUtf8(getIndexPath()));
        return std::nullopt;
    }

    bool ProbeFile::writeFill(const ProbeFillResult& fill) const
    {
        std::vector<FillEntry> entries;
        entries.reserve(fill.places.size());

        for(const auto& [block, places] : fill.places)
            entries.push_back({block, places});

        return writeFile(m_folder / k_fillName, [&](assets::BinaryWriter& writer)
        {
            writeKind(writer, k_fillMagic, fill.kind);
            writer.writeArray(fill.scene.getObjects());
            writer.writeArray(std::span<const FillEntry>(entries));
        }).has_value();
    }

    std::optional<ProbeFillResult> ProbeFile::readFill() const
    {
        const std::filesystem::path path = m_folder / k_fillName;
        std::error_code error;

        if(!std::filesystem::exists(path, error))
            return std::nullopt;

        assets::BinaryReader reader(path);
        const std::optional<ProbeKind> kind = readKind(reader, k_fillMagic);

        if(!kind)
            return std::nullopt;

        ProbeFillResult fill{.kind = *kind, .scene = SceneLook(reader.readArray<SceneLook::Object>())};

        for(const FillEntry& entry : reader.readArray<FillEntry>())
            fill.places.emplace(entry.block, entry.places);

        return reader.finish() ? std::optional(std::move(fill)) : std::nullopt;
    }

    std::optional<uint64_t> ProbeFile::writePhotos(const ProbeKind& kind, const ProbeBlock& block, std::span<const ProbeCache::Pictures> places) const
    {
        std::vector<PhotoEntry> entries;
        entries.reserve(places.size());

        for(const ProbeCache::Pictures& pictures : places)
            entries.push_back({ProbeBlock::getIndex(pictures.cell), pictures.position, static_cast<uint32_t>(pictures.words->size())});

        return writeFile(getPhotoPath(kind, block), [&](assets::BinaryWriter& writer)
        {
            writeKind(writer, k_photoMagic, kind);
            writer.write(block);
            writer.writeArray(std::span<const PhotoEntry>(entries));

            for(const ProbeCache::Pictures& pictures : places)
                writer.writeValues(std::span<const uint32_t>(*pictures.words));
        });
    }

    std::optional<uint64_t> ProbeFile::writeLights(const ProbeKind& kind, const ProbeBlock& block, const ProbeLighting& lighting, std::span<const ProbeCache::Pictures> places) const
    {
        std::vector<LightEntry> entries;
        entries.reserve(places.size());

        for(const ProbeCache::Pictures& pictures : places)
            entries.push_back({ProbeBlock::getIndex(pictures.cell), pictures.position});

        return writeFile(getLightPath(kind, block), [&](assets::BinaryWriter& writer)
        {
            writeKind(writer, k_lightMagic, kind);
            writer.write(block);
            writer.write(lighting);
            writer.writeArray(std::span<const LightEntry>(entries));

            for(const ProbeCache::Pictures& pictures : places)
                writer.write(pictures.light->words);
        });
    }

    ProbeFile::Places ProbeFile::readPhotos(const ProbeKind& kind, const ProbeBlock& block) const
    {
        const std::filesystem::path path = getPhotoPath(kind, block);
        return (m_pack ? unpackPhotos(kind, block, m_pack->read(getPackName(path))) : engine::readPhotos(assets::BinaryReader(path), kind, block)).value_or(Places());
    }

    ProbeFile::Places ProbeFile::readLights(const ProbeKind& kind, const ProbeBlock& block) const
    {
        const std::filesystem::path path = getLightPath(kind, block);
        return (m_pack ? unpackLights(kind, block, m_pack->read(getPackName(path))) : engine::readLights(assets::BinaryReader(path), kind, block)).value_or(Places());
    }

    std::optional<ProbeFile::Places> ProbeFile::unpackPhotos(const ProbeKind& kind, const ProbeBlock& block, std::span<const std::byte> bytes)
    {
        return engine::readPhotos(assets::BinaryReader(bytes), kind, block);
    }

    std::optional<ProbeFile::Places> ProbeFile::unpackLights(const ProbeKind& kind, const ProbeBlock& block, std::span<const std::byte> bytes)
    {
        return engine::readLights(assets::BinaryReader(bytes), kind, block);
    }

    bool ProbeFile::hasRoom() const
    {
        constexpr uintmax_t k_alwaysFree = 5ull * 1024 * 1024 * 1024;

        std::error_code error;
        const std::filesystem::space_info space = std::filesystem::space(m_folder.parent_path().parent_path(), error);
        return error || space.available >= k_alwaysFree;
    }

    bool ProbeFile::copyTo(const ProbeFile& other) const
    {
        std::error_code error;

        if(!std::filesystem::exists(m_folder, error))
            return true;

        std::filesystem::create_directories(other.m_folder, error);
        std::filesystem::copy(m_folder, other.m_folder, std::filesystem::copy_options::recursive | std::filesystem::copy_options::overwrite_existing, error);
        return !error;
    }

    void ProbeFile::removeBlocks() const
    {
        std::error_code error;
        std::vector<std::filesystem::path> folders;

        for(std::filesystem::directory_iterator entry(m_folder, error), end; !error && entry != end; entry.increment(error))
        {
            if(entry->is_directory())
                folders.push_back(entry->path());
        }

        for(const std::filesystem::path& folder : folders)
            std::filesystem::remove_all(folder, error);
    }

    size_t ProbeFile::removeOutdated(const std::filesystem::path& cacheDirectory, const std::unordered_set<assets::AssetId>& existing)
    {
        const std::filesystem::path directory = cacheDirectory / k_folder;
        const auto keepAll = [](const std::filesystem::path&) { return false; };

        size_t removed = assets::removeOutdatedFiles(directory, [](const std::filesystem::path& file)
        {
            return file.extension() == std::filesystem::path(k_indexName).extension() || file.extension() == k_lightExtension;
        });

        std::error_code error;
        std::vector<std::filesystem::path> outdated;

        for(std::filesystem::directory_iterator folder(directory, error), end; !error && folder != end; folder.increment(error))
        {
            const std::optional<assets::AssetId> scene = assets::AssetId::fromString(core::toUtf8(folder->path().filename()));

            if(!scene || !folder->is_directory())
                continue;

            if(!existing.contains(*scene))
            {
                outdated.push_back(folder->path());
                continue;
            }

            std::error_code cellError;
            removed += assets::removeOutdatedFiles(folder->path(), keepAll);

            for(std::filesystem::directory_iterator cell(folder->path(), cellError), last; !cellError && cell != last; cell.increment(cellError))
            {
                if(cell->is_directory())
                    removed += assets::removeOutdatedFiles(cell->path(), keepAll);
            }
        }

        for(const std::filesystem::path& folder : outdated)
        {
            const uintmax_t count = std::filesystem::remove_all(folder, error);
            removed += error ? 0 : static_cast<size_t>(count);
        }

        return removed;
    }

    const std::filesystem::path& ProbeFile::getFolder() const
    {
        return m_folder;
    }

    std::filesystem::path ProbeFile::getIndexPath() const
    {
        return m_folder / k_indexName;
    }

    std::filesystem::path ProbeFile::getPhotoPath(const ProbeKind& kind, const ProbeBlock& block) const
    {
        return getBlockPath(kind, block, k_photoExtension);
    }

    std::filesystem::path ProbeFile::getLightPath(const ProbeKind& kind, const ProbeBlock& block) const
    {
        return getBlockPath(kind, block, k_lightExtension);
    }

    FilePlace ProbeFile::getPhotoPlace(const ProbeKind& kind, const ProbeBlock& block) const
    {
        return getPlace(getPhotoPath(kind, block));
    }

    FilePlace ProbeFile::getLightPlace(const ProbeKind& kind, const ProbeBlock& block) const
    {
        return getPlace(getLightPath(kind, block));
    }

    FilePlace ProbeFile::getPlace(const std::filesystem::path& file) const
    {
        const std::optional<FilePlace> packed = m_pack ? m_pack->find(getPackName(file)) : std::nullopt;
        return packed.value_or(FilePlace{file});
    }

    std::filesystem::path ProbeFile::getBlockPath(const ProbeKind& kind, const ProbeBlock& block, std::string_view extension) const
    {
        constexpr float k_worldCell = 128.0f;

        const math::Vec3 first = math::Vec3(block.getCell(0).cell) * ProbeCell::getSpacing(block.grid, kind.spacing);
        const auto x = static_cast<int32_t>(std::floor(first.x / k_worldCell));
        const auto z = static_cast<int32_t>(std::floor(first.z / k_worldCell));

        return m_folder / std::format("{}_{}", x, z) / std::format("{}_{}_{}_{}{}", block.grid, block.block.x, block.block.y, block.block.z, extension);
    }
} //namespace vlx::engine
