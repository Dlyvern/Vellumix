#ifndef VLX_ENGINE_SCENE_FILE_HPP
#define VLX_ENGINE_SCENE_FILE_HPP

#include "engine/assets/asset_id.hpp"
#include "engine/scene.hpp"

#include <string_view>

namespace vlx::engine
{
    class GamePack;
    class ModelLoader;

    inline constexpr std::string_view k_sceneExtension = ".vlxscene";

    bool loadScene(const GamePack& pack, assets::AssetId id, Scene& scene, ModelLoader& models);
} //namespace vlx::engine

#endif //VLX_ENGINE_SCENE_FILE_HPP
