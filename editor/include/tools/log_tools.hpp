#ifndef VLX_EDITOR_TOOLS_LOG_TOOLS_HPP
#define VLX_EDITOR_TOOLS_LOG_TOOLS_HPP

namespace vlx::editor::tools
{
    class LogHistory;
    class ToolRegistry;

    void addLogTools(ToolRegistry& tools, const LogHistory& log);
} //namespace vlx::editor::tools

#endif //VLX_EDITOR_TOOLS_LOG_TOOLS_HPP
