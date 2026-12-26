#ifndef VLX_ENGINE_ASSETS_ASSET_DATABASE_HPP
#define VLX_ENGINE_ASSETS_ASSET_DATABASE_HPP

#include "engine/assets/asset_id.hpp"

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <unordered_map>

namespace vlx::engine::assets
{
    class AssetDatabase
    {
    public:
        bool scan(const std::filesystem::path& assetsDirectory);

        std::optional<std::filesystem::path> findPath(AssetId id) const;
        std::optional<AssetId> findId(const std::filesystem::path& path) const;
        size_t getCount() const;
        uint64_t getRevision() const;
        const std::filesystem::path& getRoot() const;
        std::filesystem::path getCacheDirectory() const;

        template<typename Fn>
        void eachAsset(Fn&& fn) const
        {
            for(const auto& [id, path] : m_paths)
                fn(id, path);
        }

    private:
        void addAsset(const std::filesystem::path& path);

        std::filesystem::path m_root;
        uint64_t m_revision{0};
        std::unordered_map<AssetId, std::filesystem::path> m_paths;
        std::unordered_map<std::filesystem::path, AssetId> m_ids;
    };
} //namespace vlx::engine::assets

#endif //VLX_ENGINE_ASSETS_ASSET_DATABASE_HPP
