#include "tools/tool_registry.hpp"

#include "vellumix/core/log.hpp"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <exception>
#include <format>
#include <utility>

namespace vlx::editor::tools
{
    void ToolRegistry::add(Tool tool)
    {
        const nlohmann::json schema = nlohmann::json::parse(tool.inputSchema, nullptr, false);

        if(tool.name.empty() || !tool.run || !schema.is_object() || find(tool.name))
        {
            VLX_ERROR("Tool \"{}\" is invalid or already registered", tool.name);
            return;
        }

        m_tools.push_back(std::move(tool));
    }

    nlohmann::json ToolRegistry::list() const
    {
        nlohmann::json tools = nlohmann::json::array();

        for(const Tool& tool : m_tools)
        {
            tools.push_back(
            {
                {"name", tool.name},
                {"description", tool.description},
                {"inputSchema", nlohmann::json::parse(tool.inputSchema)}
            });
        }

        return tools;
    }

    ToolResult ToolRegistry::call(std::string_view name, const nlohmann::json& arguments) const
    {
        const Tool* tool = find(name);

        if(!tool)
            return ToolResult::error(std::format("Unknown tool \"{}\"", name));

        if(!arguments.is_object())
            return ToolResult::error("Arguments must be an object");

        try
        {
            const nlohmann::json schema = nlohmann::json::parse(tool->inputSchema);
            const nlohmann::json properties = schema.value("properties", nlohmann::json::object());

            for(const auto& argument : arguments.items())
            {
                if(!properties.contains(argument.key()))
                    return ToolResult::error(std::format("Unknown argument \"{}\"", argument.key()));
            }

            for(const nlohmann::json& required : schema.value("required", nlohmann::json::array()))
            {
                if(!arguments.contains(required.get<std::string>()))
                    return ToolResult::error(std::format("Missing argument \"{}\"", required.get<std::string>()));
            }

            return tool->run(arguments);
        }
        catch(const std::exception& exception)
        {
            return ToolResult::error(exception.what());
        }
    }

    const Tool* ToolRegistry::find(std::string_view name) const
    {
        const auto found = std::find_if(m_tools.begin(), m_tools.end(), [name](const Tool& tool)
        {
            return tool.name == name;
        });

        return found != m_tools.end() ? &*found : nullptr;
    }
} //namespace vlx::editor::tools
