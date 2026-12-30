#ifndef VLX_ENGINE_MODEL_SETTINGS_HPP
#define VLX_ENGINE_MODEL_SETTINGS_HPP

#include "engine/assets/asset_database.hpp"
#include "engine/assets/asset_meta.hpp"
#include "engine/assets/material_file.hpp"

#include <filesystem>

namespace vlx::engine
{
    assets::ImportSettings readModelSettings(const assets::AssetDatabase& database, const std::filesystem::path& model);
    assets::MaterialPaths findModelMaterials(const assets::AssetDatabase& database, const std::filesystem::path& model, const assets::ImportSettings& settings);
} //namespace vlx::engine

#endif //VLX_ENGINE_MODEL_SETTINGS_HPP
