#include "model_settings.hpp"

#include "vellumix/core/log.hpp"
#include "vellumix/core/path.hpp"

#include <cstddef>
#include <optional>
#include <utility>

namespace vlx::engine
{
    assets::ImportSettings readModelSettings(const assets::AssetDatabase& database, const std::filesystem::path& model)
    {
        if(model.extension() == assets::k_materialExtension)
        {
            assets::ImportSettings settings;
            settings.materials[core::toUtf8(model.stem())].file = database.makeReference(model);
            return settings;
        }

        assets::AssetMeta meta;

        if(database.findId(model))
            assets::loadAssetMeta(assets::getMetaPath(model), meta);

        return std::move(meta.importSettings);
    }

    assets::MaterialPaths findModelMaterials(const assets::AssetDatabase& database, const std::filesystem::path& model, const assets::ImportSettings& settings)
    {
        assets::MaterialPaths paths;
        size_t missing = 0;

        for(const auto& [name, material] : settings.materials)
        {
            if(!material.file)
                continue;

            if(const std::optional<std::filesystem::path> path = database.findPath(*material.file))
                paths.emplace(name, database.getMaterialPath(*path));
            else
                ++missing;
        }

        if(missing > 0)
            VLX_WARN("Missing material files of {}: {}. These materials look like in the model file", core::toUtf8(model.filename()), missing);

        return paths;
    }
} //namespace vlx::engine
