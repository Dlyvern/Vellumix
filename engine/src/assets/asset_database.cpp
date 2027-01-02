#include "engine/assets/asset_database.hpp"

#include "engine/assets/material_file.hpp"
#include "engine/assets/model_data.hpp"
#include "engine/assets/texture_data.hpp"
#include "engine/scene_file.hpp"

#include "assets/parallel_files.hpp"

#include "vellumix/core/log.hpp"
#include "vellumix/core/path.hpp"
#include "vellumix/core/text.hpp"

#include <algorithm>
#include <system_error>
#include <utility>
#include <vector>

namespace vlx::engine::assets
{
    bool AssetDatabase::scan(const std::filesystem::path& assetsDirectory)
    {
        m_root = assetsDirectory.lexically_normal();
        ++m_revision;
        m_paths.clear();
        m_ids.clear();
        m_materialParents.clear();
        m_textures.clear();

        std::vector<std::filesystem::path> files;
        std::vector<std::filesystem::path> texturesWithMeta;

        std::error_code error;
        std::filesystem::recursive_directory_iterator file(assetsDirectory, std::filesystem::directory_options::skip_permission_denied, error);

        for(; !error && file != std::filesystem::recursive_directory_iterator(); file.increment(error))
        {
            const std::filesystem::path path = file->path().lexically_normal();
            std::error_code fileError;

            if(path.extension() == k_metaExtension)
            {
                std::filesystem::path asset = path;
                asset.replace_extension();

                if(!std::filesystem::exists(asset, fileError))
                    VLX_WARN("Asset is missing, but its meta file is still here: {}", core::toUtf8(path));
                else if(isSupportedTexture(asset))
                    texturesWithMeta.push_back(std::move(asset));
            }
            else if(file->is_regular_file(fileError))
            {
                if(isSupportedModel(path) || path.extension() == k_sceneExtension || path.extension() == k_materialExtension)
                {
                    files.push_back(path);
                }
                else if(isSupportedTexture(path))
                {
                    const auto [texture, isNew] = m_textures.try_emplace(toKey(path), Texture{path});

                    if(!isNew)
                        VLX_WARN("{} and {} differ only in upper and lower case, only the first one is used", core::toUtf8(texture->second.path), core::toUtf8(path));
                }
            }
        }

        if(error)
        {
            VLX_ERROR("Failed to scan assets in {}: {}", core::toUtf8(assetsDirectory), error.message());
            return false;
        }

        for(const std::filesystem::path& path : texturesWithMeta)
        {
            if(std::optional<std::filesystem::path> texture = findTexture(path))
                files.push_back(std::move(*texture));
        }

        std::sort(files.begin(), files.end(),[](const std::filesystem::path& left, const std::filesystem::path& right)
        {
            const size_t leftSize = left.native().size();
            const size_t rightSize = right.native().size();

            return leftSize != rightSize ? leftSize < rightSize : left < right;
        });

        std::vector<std::optional<AssetMeta>> metas(files.size());
        std::vector<std::optional<AssetReference>> parents(files.size());

        forEachFileInParallel(files.size(), [&](size_t i)
        {
            metas[i] = readMeta(files[i]);

            if(files[i].extension() == k_materialExtension)
                parents[i] = findParentMaterial(files[i]);
        });

        for(size_t i = 0; i < files.size(); ++i)
        {
            if(metas[i])
                addAsset(files[i], std::move(*metas[i]));

            if(parents[i])
                m_materialParents.emplace(files[i], std::move(*parents[i]));
        }

        VLX_INFO("Asset database: {} assets, {} textures", m_paths.size(), m_textures.size());
        return true;
    }

    void AssetDatabase::add(AssetId id, const std::filesystem::path& path)
    {
        const std::filesystem::path normal = path.lexically_normal();

        ++m_revision;
        m_paths.insert_or_assign(id, normal);
        m_ids.insert_or_assign(normal, id);
    }

    std::string AssetDatabase::toKey(const std::filesystem::path& path)
    {
        return core::toLower(core::toUtf8(path.lexically_normal()));
    }

    std::optional<AssetMeta> AssetDatabase::readMeta(const std::filesystem::path& asset)
    {
        const std::filesystem::path metaPath = getMetaPath(asset);

        std::error_code error;
        const bool exists = std::filesystem::exists(metaPath, error);

        if(error)
        {
            VLX_ERROR("Failed to check asset meta {}: {}", core::toUtf8(metaPath), error.message());
            return std::nullopt;
        }

        AssetMeta meta;

        if(!exists)
            meta.needsImport = isSupportedModel(asset);
        else if(!loadAssetMeta(metaPath, meta))
            return std::nullopt;

        return meta;
    }

    void AssetDatabase::addAsset(const std::filesystem::path& path, AssetMeta meta)
    {
        bool isNew = !meta.id.isValid();

        if(const auto original = m_paths.find(meta.id); original != m_paths.end())
        {
            VLX_WARN("{} has the same id as {}, giving it a new one", core::toUtf8(path), core::toUtf8(original->second));
            isNew = true;
        }

        if(isNew)
        {
            meta.id = AssetId::generate();

            if(!saveAssetMeta(getMetaPath(path), meta))
                return;
        }

        m_paths.emplace(meta.id, path);
        m_ids.emplace(path, meta.id);

        if(const auto texture = m_textures.find(toKey(path)); texture != m_textures.end())
            texture->second.settings = meta.textureSettings;
    }

    std::optional<std::filesystem::path> AssetDatabase::findPath(AssetId id) const
    {
        const auto found = m_paths.find(id);

        if(found == m_paths.end())
            return std::nullopt;

        return found->second;
    }

    std::optional<std::filesystem::path> AssetDatabase::findPath(const AssetReference& reference) const
    {
        if(std::optional<std::filesystem::path> path = findPath(reference.asset))
            return path;

        if(reference.lastPath.empty())
            return std::nullopt;

        const std::filesystem::path lastPath = core::fromUtf8(reference.lastPath);
        const std::filesystem::path path = (m_root / lastPath).lexically_normal();

        if(std::optional<std::filesystem::path> texture = findTexture(path))
            return texture;

        return m_ids.contains(path) || lastPath.is_absolute() ? std::optional(path) : std::nullopt;
    }

    std::optional<AssetId> AssetDatabase::findId(const std::filesystem::path& path) const
    {
        const auto found = m_ids.find(path.lexically_normal());

        if(found == m_ids.end())
            return std::nullopt;

        return found->second;
    }

    AssetReference AssetDatabase::makeReference(const std::filesystem::path& path) const
    {
        return {findId(path).value_or(AssetId{}), core::toUtf8(path.lexically_normal().lexically_relative(m_root).generic_u8string())};
    }

    MaterialPath AssetDatabase::getMaterialPath(const std::filesystem::path& material) const
    {
        const auto reference = m_materialParents.find(material.lexically_normal());

        if(reference == m_materialParents.end())
            return material;

        const std::optional<std::filesystem::path> parent = findPath(reference->second);
        const bool isUsable = parent && parent->extension() == k_materialExtension && !isChildMaterial(*parent);
        return {material, isUsable ? *parent : std::filesystem::path()};
    }

    std::vector<std::filesystem::path> AssetDatabase::findChildMaterials(const std::filesystem::path& parent) const
    {
        const std::filesystem::path path = parent.lexically_normal();
        std::vector<std::filesystem::path> children;

        for(const auto& [material, reference] : m_materialParents)
        {
            if(findPath(reference) == path)
                children.push_back(material);
        }

        return children;
    }

    bool AssetDatabase::isChildMaterial(const std::filesystem::path& material) const
    {
        return m_materialParents.contains(material.lexically_normal());
    }

    std::optional<std::filesystem::path> AssetDatabase::findTexture(const std::filesystem::path& path) const
    {
        const auto found = m_textures.find(toKey(path));

        if(found == m_textures.end())
            return std::nullopt;

        return found->second.path;
    }

    std::optional<AssetId> AssetDatabase::getOrCreateTextureId(const std::filesystem::path& texture)
    {
        const std::optional<std::filesystem::path> path = findTexture(texture);

        if(!path)
        {
            VLX_ERROR("{} is not a texture of this project", core::toUtf8(texture));
            return std::nullopt;
        }

        if(!m_ids.contains(*path))
        {
            if(std::optional<AssetMeta> meta = readMeta(*path))
                addAsset(*path, std::move(*meta));
        }

        return findId(*path);
    }

    AssetReference AssetDatabase::makeTextureReference(const std::filesystem::path& texture)
    {
        getOrCreateTextureId(texture);
        return makeReference(findTexture(texture).value_or(texture));
    }

    TextureSettings AssetDatabase::getTextureSettings(const std::filesystem::path& texture) const
    {
        const auto found = m_textures.find(toKey(texture));
        return found != m_textures.end() ? found->second.settings : TextureSettings{};
    }

    bool AssetDatabase::setTextureSettings(const std::filesystem::path& texture, const TextureSettings& settings)
    {
        const std::optional<AssetId> id = getOrCreateTextureId(texture);

        if(!id)
            return false;

        Texture& entry = m_textures.at(toKey(texture));

        if(!saveAssetMeta(getMetaPath(entry.path), {.id = *id, .textureSettings = settings}))
            return false;

        entry.settings = settings;
        return true;
    }

    const std::filesystem::path& AssetDatabase::getRoot() const
    {
        return m_root;
    }

    std::filesystem::path AssetDatabase::getCacheDirectory() const
    {
        return m_root.parent_path() / ".vlxcache";
    }

    size_t AssetDatabase::getCount() const
    {
        return m_paths.size();
    }

    uint64_t AssetDatabase::getRevision() const
    {
        return m_revision;
    }
} //namespace vlx::engine::assets
