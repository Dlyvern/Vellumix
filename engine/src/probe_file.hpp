#ifndef VLX_ENGINE_PROBE_FILE_HPP
#define VLX_ENGINE_PROBE_FILE_HPP

#include "probe_block.hpp"
#include "probe_cache.hpp"
#include "probe_fill_result.hpp"
#include "probe_index.hpp"
#include "probe_light.hpp"
#include "world_look.hpp"

#include "engine/assets/asset_id.hpp"
#include "engine/streaming/stream_queue.hpp"

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <optional>
#include <span>
#include <string_view>
#include <unordered_set>
#include <vector>

namespace vlx::engine::assets
{
    class BinaryReader;
    class BinaryWriter;
} //namespace vlx::engine::assets

namespace vlx::engine
{
    class PackFile;

    class ProbeFile
    {
    public:
        using Places = std::vector<ProbeCache::Pictures>;

        ProbeFile(const std::filesystem::path& cacheDirectory, assets::AssetId scene);
        ProbeFile(std::shared_ptr<const PackFile> pack, assets::AssetId scene);

        bool writeIndex(const ProbeIndex& index) const;
        std::optional<ProbeIndex> readIndex() const;

        bool writeFill(const ProbeFillResult& fill) const;
        std::optional<ProbeFillResult> readFill() const;

        std::optional<uint64_t> writePhotos(const ProbeKind& kind, const ProbeBlock& block, std::span<const ProbeCache::Pictures> places) const;
        std::optional<uint64_t> writeLights(const ProbeKind& kind, const ProbeBlock& block, const ProbeLighting& lighting, std::span<const ProbeCache::Pictures> places) const;
        Places readPhotos(const ProbeKind& kind, const ProbeBlock& block) const;
        Places readLights(const ProbeKind& kind, const ProbeBlock& block) const;

        static std::optional<Places> unpackPhotos(const ProbeKind& kind, const ProbeBlock& block, std::span<const std::byte> bytes);
        static std::optional<Places> unpackLights(const ProbeKind& kind, const ProbeBlock& block, std::span<const std::byte> bytes);

        bool hasRoom() const;
        bool copyTo(const ProbeFile& other) const;
        void removeBlocks() const;
        static size_t removeOutdated(const std::filesystem::path& cacheDirectory, const std::unordered_set<assets::AssetId>& existing);

        const std::filesystem::path& getFolder() const;
        std::filesystem::path getIndexPath() const;
        std::filesystem::path getPhotoPath(const ProbeKind& kind, const ProbeBlock& block) const;
        std::filesystem::path getLightPath(const ProbeKind& kind, const ProbeBlock& block) const;
        FilePlace getPhotoPlace(const ProbeKind& kind, const ProbeBlock& block) const;
        FilePlace getLightPlace(const ProbeKind& kind, const ProbeBlock& block) const;

        bool operator==(const ProbeFile&) const = default;

    private:
        struct CellEntry;

        static void writeWorld(assets::BinaryWriter& writer, const WorldLook& world);
        static WorldLook readWorld(assets::BinaryReader& reader, bool hasCells);

        std::filesystem::path getBlockPath(const ProbeKind& kind, const ProbeBlock& block, std::string_view extension) const;
        FilePlace getPlace(const std::filesystem::path& file) const;

        std::shared_ptr<const PackFile> m_pack;
        std::filesystem::path m_folder;
    };
} //namespace vlx::engine

#endif //VLX_ENGINE_PROBE_FILE_HPP
