#ifndef VLX_EDITOR_SURFACE_NUMBERS_HPP
#define VLX_EDITOR_SURFACE_NUMBERS_HPP

#include "material_document.hpp"

#include "engine/assets/material_file.hpp"
#include "engine/assets/shader_graph.hpp"

#include "vellumix/ui/node_view.hpp"

#include <optional>

namespace vlx::editor
{
    bool isSurfaceInputUsed(const engine::assets::MaterialFile& material, engine::assets::SurfaceInput input);
    std::optional<ui::NodeNumber> findSurfaceNumber(const MaterialDocument& document, engine::assets::SurfaceInput input);
    void changeSurfaceNumber(MaterialDocument& document, engine::assets::SurfaceInput input, float number);
} //namespace vlx::editor

#endif //VLX_EDITOR_SURFACE_NUMBERS_HPP
