#include "tools/log_tools.hpp"

#include "tools/json_convert.hpp"
#include "tools/log_history.hpp"
#include "tools/tool_registry.hpp"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cstdint>
#include <format>
#include <stdexcept>
#include <string>

namespace vlx::editor::tools
{
    namespace
    {
        core::LogLevel toLogLevel(const std::string& name)
        {
            for(const core::LogLevel level : {core::LogLevel::Info, core::LogLevel::Warn, core::LogLevel::Error})
            {
                if(core::getLogLevelName(level) == name)
                    return level;
            }

            throw std::invalid_argument(std::format("Unknown level \"{}\", it must be info, warn or error", name));
        }
    } //namespace

    void addLogTools(ToolRegistry& tools, const LogHistory& log)
    {
        tools.add({
            .name = "log_read",
            .description = "Messages of the editor, oldest first: from its start, or only newer ones when since is the next of an earlier answer. To see whether something causes errors, call it before with limit 0, do it, then call it again with since. warnings and errors count everything from since on, also what level, text and limit leave out. left_out are older messages that fit but went over the limit, forgotten those the editor no longer remembers, it keeps the last 5000. seconds count from the start of the editor. Messages of the Vulkan validation start with [vulkan], only a Debug editor has them. A warning or error that comes again within 5 seconds is not listed again. After a crash editor_connection still shows the end of the log.",
            .inputSchema = R"({
                "type": "object",
                "properties": {
                    "since": {"type": "integer", "minimum": 0, "description": "Only messages from this number on, take next of an earlier answer. Default from the start of the editor"},
                    "level": {"type": "string", "enum": ["info", "warn", "error"], "description": "The least important messages to list, warn lists warnings and errors. Default info, everything"},
                    "text": {"type": "string", "description": "Only messages that contain this text, ignoring case, for example [vulkan]"},
                    "limit": {"type": "integer", "minimum": 0, "maximum": 1000, "description": "Lists only the newest ones, default 100. 0 gives just the counts and next"}
                }
            })",
            .run = [&](const nlohmann::json& arguments)
            {
                LogHistory::Filter filter;
                uint32_t limit = static_cast<uint32_t>(filter.limit);

                read(arguments, "since", filter.since);
                read(arguments, "limit", limit);
                filter.limit = std::min(limit, 1000u);
                filter.text = arguments.value("text", std::string());

                if(arguments.contains("level"))
                    filter.lowestLevel = toLogLevel(arguments.at("level").get<std::string>());

                const LogHistory::Result result = log.read(filter);

                if(filter.since > result.next)
                    throw std::invalid_argument(std::format("There is no message {} yet, the next one is {}. since must come from an answer of the same editor", filter.since, result.next));

                nlohmann::json messages = nlohmann::json::array();

                for(const LogHistory::Message& message : result.messages)
                    messages.push_back({{"number", message.number}, {"seconds", toNumber(message.seconds)}, {"level", core::getLogLevelName(message.level)}, {"text", message.text}});

                return toResult(
                {
                    {"messages", messages},
                    {"left_out", result.leftOut},
                    {"forgotten", result.forgotten},
                    {"warnings", result.warnings},
                    {"errors", result.errors},
                    {"next", result.next}
                });
            }
        });
    }
} //namespace vlx::editor::tools
