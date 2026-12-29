#ifndef VLX_ENGINE_PROBE_FILE_HPP
#define VLX_ENGINE_PROBE_FILE_HPP

#include "probe_block.hpp"
#include "probe_cache.hpp"
#include "probe_index.hpp"
#include "probe_light.hpp"

#include "engine/assets/asset_id.hpp"

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <span>
#include <string_view>
#include <unordered_set>
#include <vector>

namespace vlx::engine
{
    class ProbeFile
    {
    public:
        using Places = std::vector<ProbeCache::Pictures>;

        ProbeFile(const std::filesystem::path& cacheDirectory, assets::AssetId scene);

        bool writeIndex(const ProbeIndex& index) const;
        std::optional<ProbeIndex> readIndex() const;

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

        bool operator==(const ProbeFile&) const = default;

    private:
        std::filesystem::path getBlockPath(const ProbeKind& kind, const ProbeBlock& block, std::string_view extension) const;

        std::filesystem::path m_folder;
    };
} //namespace vlx::engine

#endif //VLX_ENGINE_PROBE_FILE_HPP
