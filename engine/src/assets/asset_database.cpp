#include "engine/assets/asset_database.hpp"

#include "engine/assets/asset_meta.hpp"
#include "engine/assets/model_data.hpp"
#include "engine/scene_file.hpp"

#include "vellumix/core/log.hpp"
#include "vellumix/core/path.hpp"

#include <algorithm>
#include <system_error>
#include <vector>

namespace vlx::engine::assets
{
    bool AssetDatabase::scan(const std::filesystem::path& assetsDirectory)
    {
        m_root = assetsDirectory.lexically_normal();
        ++m_revision;
        m_paths.clear();
        m_ids.clear();

        std::vector<std::filesystem::path> files;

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
            }
            else if(file->is_regular_file(fileError) && (isSupportedModel(path) || path.extension() == k_sceneExtension))
            {
                files.push_back(path);
            }
        }

        if(error)
        {
            VLX_ERROR("Failed to scan assets in {}: {}", core::toUtf8(assetsDirectory), error.message());
            return false;
        }

        std::sort(files.begin(), files.end(), [](const std::filesystem::path& left, const std::filesystem::path& right)
        {
            const size_t leftSize = left.native().size();
            const size_t rightSize = right.native().size();

            return leftSize != rightSize ? leftSize < rightSize : left < right;
        });

        for(const std::filesystem::path& path : files)
            addAsset(path);

        VLX_INFO("Asset database: {} assets", m_paths.size());
        return true;
    }

    void AssetDatabase::addAsset(const std::filesystem::path& path)
    {
        const std::filesystem::path metaPath = getMetaPath(path);

        AssetMeta meta;
        std::error_code error;
        bool isNew = !std::filesystem::exists(metaPath, error);

        if(error)
        {
            VLX_ERROR("Failed to check asset meta {}: {}", core::toUtf8(metaPath), error.message());
            return;
        }

        if(isNew)
        {
            meta.needsImport = isSupportedModel(path);
        }
        else
        {
            if(!loadAssetMeta(metaPath, meta))
                return;

            const auto original = m_paths.find(meta.id);

            if(original != m_paths.end())
            {
                VLX_WARN("{} has the same id as {}, giving it a new one", core::toUtf8(path), core::toUtf8(original->second));
                isNew = true;
            }
        }

        if(isNew)
        {
            meta.id = AssetId::generate();

            if(!saveAssetMeta(metaPath, meta))
                return;
        }

        m_paths.emplace(meta.id, path);
        m_ids.emplace(path, meta.id);
    }

    std::optional<std::filesystem::path> AssetDatabase::findPath(AssetId id) const
    {
        const auto found = m_paths.find(id);

        if(found == m_paths.end())
            return std::nullopt;

        return found->second;
    }

    std::optional<AssetId> AssetDatabase::findId(const std::filesystem::path& path) const
    {
        const auto found = m_ids.find(path.lexically_normal());

        if(found == m_ids.end())
            return std::nullopt;

        return found->second;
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
