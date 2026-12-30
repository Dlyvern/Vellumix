#ifndef VLX_ENGINE_PACK_PACK_NAMES_HPP
#define VLX_ENGINE_PACK_PACK_NAMES_HPP

#include "engine/assets/asset_id.hpp"

#include <cstdint>
#include <format>
#include <string>
#include <string_view>

namespace vlx::engine::pack
{
    inline constexpr std::string_view k_startScene = "start_scene";
    inline constexpr std::string_view k_settings = "settings";
    inline constexpr std::string_view k_libraries = "libraries";
    inline constexpr std::string_view k_modelFolder = "models/";
    inline constexpr std::string_view k_shaderFolder = "shaders/";
    inline constexpr std::string_view k_shaderVersion = "shader_version";

    inline std::string getSceneName(assets::AssetId scene)
    {
        return "scenes/" + scene.toString();
    }

    inline std::string getModelName(assets::AssetId model)
    {
        return std::string(k_modelFolder) + model.toString();
    }

    inline std::string getTextureName(uint32_t number)
    {
        return std::format("textures/{}", number);
    }

    inline std::string getShaderName(uint32_t number)
    {
        return std::string(k_shaderFolder) + std::to_string(number);
    }

    inline std::string getLightName(assets::AssetId scene, std::string_view file)
    {
        return std::format("probes/{}/{}", scene.toString(), file);
    }
} //namespace vlx::engine::pack

#endif //VLX_ENGINE_PACK_PACK_NAMES_HPP
