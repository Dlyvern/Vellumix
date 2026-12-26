#ifndef VLX_ENGINE_SCENE_FILE_HPP
#define VLX_ENGINE_SCENE_FILE_HPP

#include "engine/asset_store.hpp"
#include "engine/assets/asset_database.hpp"
#include "engine/model_loader.hpp"
#include "engine/scene.hpp"

#include <filesystem>
#include <optional>
#include <string>
#include <string_view>

namespace vlx::engine
{
    inline constexpr std::string_view k_sceneExtension = ".vlxscene";

    std::optional<std::string> writeScene(Scene& scene, const AssetStore& assets, const assets::AssetDatabase& database);
    bool saveScene(const std::filesystem::path& path, Scene& scene, const AssetStore& assets, const assets::AssetDatabase& database);
    bool loadScene(const std::filesystem::path& path, Scene& scene, ModelLoader& models);
} //namespace vlx::engine

#endif //VLX_ENGINE_SCENE_FILE_HPP
