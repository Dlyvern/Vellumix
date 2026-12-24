#ifndef VLX_EDITOR_TOOLS_TOOL_RESULT_HPP
#define VLX_EDITOR_TOOLS_TOOL_RESULT_HPP

#include <cstdint>
#include <functional>
#include <optional>
#include <span>
#include <string>

namespace vlx::editor::tools
{
    class ToolResult
    {
    public:
        enum class Type
        {
            Text,
            Png,
            Error,
            Deferred
        };

        using Poll = std::function<std::optional<ToolResult>()>;

        static ToolResult text(std::string text);
        static ToolResult png(std::span<const uint8_t> bytes);
        static ToolResult error(std::string message);
        static ToolResult deferred(Poll poll);

        Type getType() const;
        const std::string& getData() const;

        std::optional<ToolResult> poll() const;

    private:
        ToolResult(Type type, std::string data);

        Type m_type{Type::Text};
        std::string m_data;
        Poll m_poll;
    };
} //namespace vlx::editor::tools

#endif //VLX_EDITOR_TOOLS_TOOL_RESULT_HPP
