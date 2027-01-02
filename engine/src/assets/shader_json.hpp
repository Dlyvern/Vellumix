#ifndef VLX_ENGINE_ASSETS_SHADER_JSON_HPP
#define VLX_ENGINE_ASSETS_SHADER_JSON_HPP

#include "engine/assets/material_parent.hpp"
#include "engine/assets/shader_graph.hpp"

#include <nlohmann/json.hpp>

#include <optional>

namespace vlx::engine::assets
{
    std::optional<ShaderGraph> readShader(const nlohmann::json& material);
    void writeShader(const ShaderGraph& graph, nlohmann::json& material);

    std::optional<MaterialParent> readParent(const nlohmann::json& material);
    void writeParent(const MaterialParent& parent, nlohmann::json& material);
} //namespace vlx::engine::assets

#endif //VLX_ENGINE_ASSETS_SHADER_JSON_HPP
