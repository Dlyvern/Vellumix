#ifndef VLX_EDITOR_EDITOR_STYLE_HPP
#define VLX_EDITOR_EDITOR_STYLE_HPP

#include "imgui.h"
#include "ImGuizmo.h"

namespace vlx::editor
{
    void applyVellumStyle(ImGuiStyle& style);
    void applyVellumGizmoStyle(ImGuizmo::Style& style);

} //namespace vlx::editor

#endif //VLX_EDITOR_EDITOR_STYLE_HPP
