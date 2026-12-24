#ifndef VLX_EDITOR_TOOLS_CAMERA_TOOLS_HPP
#define VLX_EDITOR_TOOLS_CAMERA_TOOLS_HPP

namespace vlx::editor
{
    class EditorCamera;
}

namespace vlx::editor::tools
{
    class ToolRegistry;

    void addCameraTools(ToolRegistry& tools, EditorCamera& camera);
} //namespace vlx::editor::tools

#endif //VLX_EDITOR_TOOLS_CAMERA_TOOLS_HPP
