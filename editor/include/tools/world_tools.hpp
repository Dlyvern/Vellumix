#ifndef VLX_EDITOR_TOOLS_WORLD_TOOLS_HPP
#define VLX_EDITOR_TOOLS_WORLD_TOOLS_HPP

namespace vlx::editor
{
    class Editor;
}

namespace vlx::editor::tools
{
    class ToolRegistry;

    void addWorldTools(ToolRegistry& tools, Editor& editor);
} //namespace vlx::editor::tools

#endif //VLX_EDITOR_TOOLS_WORLD_TOOLS_HPP
