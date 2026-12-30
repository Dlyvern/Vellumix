#ifndef VLX_EDITOR_MAKE_SHADER_HPP
#define VLX_EDITOR_MAKE_SHADER_HPP

#include "engine/assets/material_file.hpp"
#include "engine/assets/shader_graph.hpp"

namespace vlx::editor
{
    engine::assets::ShaderGraph makeShader(const engine::assets::MaterialFile& material);

    float getBoxWidth(engine::assets::ShaderNodeType type);
} //namespace vlx::editor

#endif //VLX_EDITOR_MAKE_SHADER_HPP
