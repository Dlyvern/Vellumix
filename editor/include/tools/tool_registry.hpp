#ifndef VLX_EDITOR_TOOLS_TOOL_REGISTRY_HPP
#define VLX_EDITOR_TOOLS_TOOL_REGISTRY_HPP

#include "tool_result.hpp"

#include <nlohmann/json_fwd.hpp>

#include <functional>
#include <string>
#include <string_view>
#include <vector>

namespace vlx::editor::tools
{
    struct Tool
    {
        std::string name;
        std::string description;
        std::string inputSchema;
        std::function<ToolResult(const nlohmann::json& arguments)> run;
    };

    class ToolRegistry
    {
    public:
        void add(Tool tool);

        nlohmann::json list() const;
        ToolResult call(std::string_view name, const nlohmann::json& arguments) const;

    private:
        const Tool* find(std::string_view name) const;

        std::vector<Tool> m_tools;
    };
} //namespace vlx::editor::tools

#endif //VLX_EDITOR_TOOLS_TOOL_REGISTRY_HPP
