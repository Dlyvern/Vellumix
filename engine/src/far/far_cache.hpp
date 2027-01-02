#ifndef VLX_ENGINE_FAR_CACHE_HPP
#define VLX_ENGINE_FAR_CACHE_HPP

#include "assets/binary_file.hpp"
#include "far/far_object.hpp"

#include "engine/assets/asset_id.hpp"
#include "engine/cell_info.hpp"
#include "engine/cell_place.hpp"

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <map>
#include <optional>
#include <span>
#include <unordered_set>

namespace vlx::engine
{
    class FarCache
    {
    public:
        FarCache(const std::filesystem::path& cacheDirectory, assets::AssetId scene);

        bool isCurrent(const CellPlace& place, uint64_t key) const;
        bool save(const CellPlace& place, uint64_t key, const FarVersion& version) const;
        std::optional<FarVersion> load(const CellPlace& place) const;
        static std::optional<FarVersion> read(std::span<const std::byte> bytes);
        size_t removeOthers(const std::map<CellPlace, CellInfo>& cells) const;
        static size_t removeOutdated(const std::filesystem::path& cacheDirectory, const std::unordered_set<assets::AssetId>& existing);

        const std::filesystem::path& getFolder() const;
        std::filesystem::path getFile(const CellPlace& place) const;

    private:
        static std::optional<FarVersion> read(assets::BinaryReader& reader);

        std::filesystem::path m_folder;
    };
} //namespace vlx::engine

#endif //VLX_ENGINE_FAR_CACHE_HPP
