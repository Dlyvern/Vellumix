#include "editor_style.hpp"

namespace vlx::editor
{
    void applyVellumStyle(ImGuiStyle& style)
    {
        style.WindowPadding = ImVec2(10.0f, 8.0f);
        style.FramePadding = ImVec2(8.0f, 4.0f);
        style.ItemSpacing = ImVec2(8.0f, 6.0f);
        style.ItemInnerSpacing = ImVec2(6.0f, 4.0f);
        style.CellPadding = ImVec2(6.0f, 3.0f);
        style.SeparatorTextPadding = ImVec2(16.0f, 4.0f);
        style.IndentSpacing = 16.0f;
        style.ScrollbarSize = 12.0f;
        style.GrabMinSize = 10.0f;
        style.WindowRounding = 4.0f;
        style.ChildRounding = 4.0f;
        style.FrameRounding = 3.0f;
        style.PopupRounding = 4.0f;
        style.ScrollbarRounding = 6.0f;
        style.GrabRounding = 3.0f;
        style.TabRounding = 3.0f;
        style.MenuItemRounding = 3.0f;
        style.WindowBorderSize = 1.0f;
        style.ChildBorderSize = 1.0f;
        style.PopupBorderSize = 1.0f;
        style.FrameBorderSize = 0.0f;
        style.TabBorderSize = 0.0f;
        style.TabBarBorderSize = 1.0f;
        style.TabBarOverlineSize = 2.0f;
        style.SeparatorTextBorderSize = 2.0f;
        style.DockingSeparatorSize = 2.0f;

        ImVec4* colors = style.Colors;
        colors[ImGuiCol_Text] = ImVec4(0.855f, 0.867f, 0.886f, 1.00f);
        colors[ImGuiCol_TextDisabled] = ImVec4(0.553f, 0.584f, 0.624f, 1.00f);
        colors[ImGuiCol_WindowBg] = ImVec4(0.118f, 0.129f, 0.145f, 1.00f);
        colors[ImGuiCol_ChildBg] = ImVec4(0.118f, 0.129f, 0.145f, 0.00f);
        colors[ImGuiCol_PopupBg] = ImVec4(0.141f, 0.157f, 0.173f, 1.00f);
        colors[ImGuiCol_Border] = ImVec4(0.212f, 0.231f, 0.259f, 1.00f);
        colors[ImGuiCol_BorderShadow] = ImVec4(0.090f, 0.098f, 0.110f, 0.00f);
        colors[ImGuiCol_FrameBg] = ImVec4(0.165f, 0.180f, 0.200f, 1.00f);
        colors[ImGuiCol_FrameBgHovered] = ImVec4(0.208f, 0.227f, 0.251f, 1.00f);
        colors[ImGuiCol_FrameBgActive] = ImVec4(0.290f, 0.290f, 0.275f, 1.00f);
        colors[ImGuiCol_TitleBg] = ImVec4(0.090f, 0.098f, 0.110f, 1.00f);
        colors[ImGuiCol_TitleBgActive] = ImVec4(0.090f, 0.098f, 0.110f, 1.00f);
        colors[ImGuiCol_TitleBgCollapsed] = ImVec4(0.090f, 0.098f, 0.110f, 1.00f);
        colors[ImGuiCol_MenuBarBg] = ImVec4(0.090f, 0.098f, 0.110f, 1.00f);
        colors[ImGuiCol_ScrollbarBg] = ImVec4(0.118f, 0.129f, 0.145f, 0.00f);
        colors[ImGuiCol_ScrollbarGrab] = ImVec4(0.208f, 0.227f, 0.251f, 1.00f);
        colors[ImGuiCol_ScrollbarGrabHovered] = ImVec4(0.310f, 0.333f, 0.365f, 1.00f);
        colors[ImGuiCol_ScrollbarGrabActive] = ImVec4(0.780f, 0.686f, 0.510f, 1.00f);
        colors[ImGuiCol_CheckMark] = ImVec4(0.863f, 0.784f, 0.620f, 1.00f);
        colors[ImGuiCol_CheckboxSelectedBg] = ImVec4(0.165f, 0.180f, 0.200f, 1.00f);
        colors[ImGuiCol_SliderGrab] = ImVec4(0.863f, 0.784f, 0.620f, 1.00f);
        colors[ImGuiCol_SliderGrabActive] = ImVec4(0.914f, 0.855f, 0.733f, 1.00f);
        colors[ImGuiCol_Button] = ImVec4(0.165f, 0.180f, 0.200f, 1.00f);
        colors[ImGuiCol_ButtonHovered] = ImVec4(0.208f, 0.227f, 0.251f, 1.00f);
        colors[ImGuiCol_ButtonActive] = ImVec4(0.373f, 0.361f, 0.325f, 1.00f);
        colors[ImGuiCol_Header] = ImVec4(0.263f, 0.239f, 0.192f, 1.00f);
        colors[ImGuiCol_HeaderHovered] = ImVec4(0.235f, 0.235f, 0.224f, 1.00f);
        colors[ImGuiCol_HeaderActive] = ImVec4(0.353f, 0.322f, 0.255f, 1.00f);
        colors[ImGuiCol_Separator] = ImVec4(0.212f, 0.231f, 0.259f, 1.00f);
        colors[ImGuiCol_SeparatorHovered] = ImVec4(0.914f, 0.855f, 0.733f, 1.00f);
        colors[ImGuiCol_SeparatorActive] = ImVec4(0.863f, 0.784f, 0.620f, 1.00f);
        colors[ImGuiCol_ResizeGrip] = ImVec4(0.212f, 0.231f, 0.259f, 0.50f);
        colors[ImGuiCol_ResizeGripHovered] = ImVec4(0.914f, 0.855f, 0.733f, 0.60f);
        colors[ImGuiCol_ResizeGripActive] = ImVec4(0.863f, 0.784f, 0.620f, 0.90f);
        colors[ImGuiCol_InputTextCursor] = ImVec4(0.855f, 0.867f, 0.886f, 1.00f);
        colors[ImGuiCol_TabHovered] = ImVec4(0.208f, 0.227f, 0.251f, 1.00f);
        colors[ImGuiCol_Tab] = ImVec4(0.106f, 0.114f, 0.129f, 1.00f);
        colors[ImGuiCol_TabSelected] = ImVec4(0.118f, 0.129f, 0.145f, 1.00f);
        colors[ImGuiCol_TabSelectedOverline] = ImVec4(0.863f, 0.784f, 0.620f, 1.00f);
        colors[ImGuiCol_TabDimmed] = ImVec4(0.106f, 0.114f, 0.129f, 1.00f);
        colors[ImGuiCol_TabDimmedSelected] = ImVec4(0.118f, 0.129f, 0.145f, 1.00f);
        colors[ImGuiCol_TabDimmedSelectedOverline] = ImVec4(0.118f, 0.129f, 0.145f, 0.00f);
        colors[ImGuiCol_DockingPreview] = ImVec4(0.863f, 0.784f, 0.620f, 0.35f);
        colors[ImGuiCol_DockingEmptyBg] = ImVec4(0.090f, 0.098f, 0.110f, 1.00f);
        colors[ImGuiCol_PlotLines] = ImVec4(0.553f, 0.584f, 0.624f, 1.00f);
        colors[ImGuiCol_PlotLinesHovered] = ImVec4(0.914f, 0.855f, 0.733f, 1.00f);
        colors[ImGuiCol_PlotHistogram] = ImVec4(0.863f, 0.784f, 0.620f, 1.00f);
        colors[ImGuiCol_PlotHistogramHovered] = ImVec4(0.914f, 0.855f, 0.733f, 1.00f);
        colors[ImGuiCol_TableHeaderBg] = ImVec4(0.165f, 0.180f, 0.200f, 1.00f);
        colors[ImGuiCol_TableBorderStrong] = ImVec4(0.212f, 0.231f, 0.259f, 1.00f);
        colors[ImGuiCol_TableBorderLight] = ImVec4(0.173f, 0.192f, 0.212f, 1.00f);
        colors[ImGuiCol_TableRowBg] = ImVec4(0.118f, 0.129f, 0.145f, 0.00f);
        colors[ImGuiCol_TableRowBgAlt] = ImVec4(0.855f, 0.867f, 0.886f, 0.03f);
        colors[ImGuiCol_TextLink] = ImVec4(0.863f, 0.784f, 0.620f, 1.00f);
        colors[ImGuiCol_TextSelectedBg] = ImVec4(0.863f, 0.784f, 0.620f, 0.30f);
        colors[ImGuiCol_TreeLines] = ImVec4(0.212f, 0.231f, 0.259f, 1.00f);
        colors[ImGuiCol_DragDropTarget] = ImVec4(0.863f, 0.784f, 0.620f, 1.00f);
        colors[ImGuiCol_DragDropTargetBg] = ImVec4(0.863f, 0.784f, 0.620f, 0.12f);
        colors[ImGuiCol_UnsavedMarker] = ImVec4(0.855f, 0.867f, 0.886f, 1.00f);
        colors[ImGuiCol_NavCursor] = ImVec4(0.863f, 0.784f, 0.620f, 1.00f);
        colors[ImGuiCol_NavWindowingHighlight] = ImVec4(0.855f, 0.867f, 0.886f, 0.70f);
        colors[ImGuiCol_NavWindowingDimBg] = ImVec4(0.090f, 0.098f, 0.110f, 0.60f);
        colors[ImGuiCol_ModalWindowDimBg] = ImVec4(0.090f, 0.098f, 0.110f, 0.60f);
    }

    void applyVellumGizmoStyle(ImGuizmo::Style& style)
    {
        ImVec4* colors = style.Colors;

        colors[ImGuizmo::DIRECTION_X] = ImVec4(0.851f, 0.361f, 0.333f, 1.00f);
        colors[ImGuizmo::DIRECTION_Y] = ImVec4(0.549f, 0.761f, 0.361f, 1.00f);
        colors[ImGuizmo::DIRECTION_Z] = ImVec4(0.361f, 0.561f, 0.863f, 1.00f);
        colors[ImGuizmo::PLANE_X] = ImVec4(0.851f, 0.361f, 0.333f, 0.38f);
        colors[ImGuizmo::PLANE_Y] = ImVec4(0.549f, 0.761f, 0.361f, 0.38f);
        colors[ImGuizmo::PLANE_Z] = ImVec4(0.361f, 0.561f, 0.863f, 0.38f);
        colors[ImGuizmo::SELECTION] = ImVec4(0.863f, 0.784f, 0.620f, 1.00f);
    }

} //namespace vlx::editor
