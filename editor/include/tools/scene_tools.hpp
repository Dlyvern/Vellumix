#ifndef VLX_EDITOR_TOOLS_SCENE_TOOLS_HPP
#define VLX_EDITOR_TOOLS_SCENE_TOOLS_HPP

namespace vlx::editor
{
    class Editor;
}

namespace vlx::editor::tools
{
    class ToolRegistry;

    void addSceneTools(ToolRegistry& tools, Editor& editor);
} //namespace vlx::editor::tools

#endif //VLX_EDITOR_TOOLS_SCENE_TOOLS_HPP
