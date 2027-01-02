#ifndef VLX_ENGINE_PACK_PACK_NAMES_HPP
#define VLX_ENGINE_PACK_PACK_NAMES_HPP

#include "engine/assets/asset_id.hpp"
#include "engine/cell_place.hpp"

#include <cstdint>
#include <format>
#include <string>
#include <string_view>

namespace vlx::engine::pack
{
    inline constexpr std::string_view k_startScene = "start_scene";
    inline constexpr std::string_view k_settings = "settings";
    inline constexpr std::string_view k_libraries = "libraries";
    inline constexpr std::string_view k_scriptMaterials = "script_materials";
    inline constexpr std::string_view k_modelFolder = "models/";
    inline constexpr std::string_view k_shaderFolder = "shaders/";
    inline constexpr std::string_view k_shaderVersion = "shader_version";

    inline std::string getSceneName(assets::AssetId scene)
    {
        return "scenes/" + scene.toString();
    }

    inline std::string getCellFolder(assets::AssetId scene)
    {
        return getSceneName(scene) + '/';
    }

    inline std::string getCellName(assets::AssetId scene, const CellPlace& place)
    {
        return getCellFolder(scene) + place.getName();
    }

    inline std::string getModelName(assets::AssetId model)
    {
        return std::string(k_modelFolder) + model.toString();
    }

    inline std::string getMaterialsName(assets::AssetId model)
    {
        return "materials/" + model.toString();
    }

    inline std::string getTextureName(uint32_t number)
    {
        return std::format("textures/{}", number);
    }

    inline std::string getShaderName(uint32_t number)
    {
        return std::string(k_shaderFolder) + std::to_string(number);
    }

    inline std::string getFarListName(assets::AssetId scene)
    {
        return "far/" + scene.toString();
    }

    inline std::string getFarName(assets::AssetId scene, const CellPlace& place)
    {
        return getFarListName(scene) + '/' + place.getName();
    }

    inline std::string getLightName(assets::AssetId scene, std::string_view file)
    {
        return std::format("probes/{}/{}", scene.toString(), file);
    }
} //namespace vlx::engine::pack

#endif //VLX_ENGINE_PACK_PACK_NAMES_HPP
