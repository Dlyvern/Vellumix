#ifndef VLX_ENGINE_ASSETS_ASSET_DATABASE_HPP
#define VLX_ENGINE_ASSETS_ASSET_DATABASE_HPP

#include "engine/assets/asset_id.hpp"
#include "engine/assets/asset_meta.hpp"
#include "engine/assets/asset_reference.hpp"
#include "engine/assets/material_path.hpp"

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <unordered_map>
#include <vector>

namespace vlx::engine::assets
{
    class AssetDatabase
    {
    public:
        bool scan(const std::filesystem::path& assetsDirectory);
        void add(AssetId id, const std::filesystem::path& path);

        std::optional<std::filesystem::path> findPath(AssetId id) const;
        std::optional<std::filesystem::path> findPath(const AssetReference& reference) const;
        std::optional<AssetId> findId(const std::filesystem::path& path) const;
        AssetReference makeReference(const std::filesystem::path& path) const;
        size_t getCount() const;
        uint64_t getRevision() const;
        const std::filesystem::path& getRoot() const;
        std::filesystem::path getCacheDirectory() const;

        MaterialPath getMaterialPath(const std::filesystem::path& material) const;
        std::vector<std::filesystem::path> findChildMaterials(const std::filesystem::path& parent) const;
        bool isChildMaterial(const std::filesystem::path& material) const;

        std::optional<std::filesystem::path> findTexture(const std::filesystem::path& path) const;
        std::optional<AssetId> getOrCreateTextureId(const std::filesystem::path& texture);
        AssetReference makeTextureReference(const std::filesystem::path& texture);
        TextureSettings getTextureSettings(const std::filesystem::path& texture) const;
        bool setTextureSettings(const std::filesystem::path& texture, const TextureSettings& settings);

        template<typename Fn>
        void eachAsset(Fn&& fn) const
        {
            for(const auto& [id, path] : m_paths)
                fn(id, path);
        }

        template<typename Fn>
        void eachTexture(Fn&& fn) const
        {
            for(const auto& [key, texture] : m_textures)
                fn(texture.path);
        }

    private:
        struct Texture
        {
            std::filesystem::path path;
            TextureSettings settings;
        };

        static std::string toKey(const std::filesystem::path& path);
        static std::optional<AssetMeta> readMeta(const std::filesystem::path& asset);

        void addAsset(const std::filesystem::path& path, AssetMeta meta);

        std::filesystem::path m_root;
        uint64_t m_revision{0};
        std::unordered_map<AssetId, std::filesystem::path> m_paths;
        std::unordered_map<std::filesystem::path, AssetId> m_ids;
        std::unordered_map<std::filesystem::path, AssetReference> m_materialParents;
        std::unordered_map<std::string, Texture> m_textures;
    };
} //namespace vlx::engine::assets

#endif //VLX_ENGINE_ASSETS_ASSET_DATABASE_HPP
