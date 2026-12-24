#include "tools/tool_result.hpp"

#include "tools/base64.hpp"

#include <utility>

namespace vlx::editor::tools
{
    ToolResult::ToolResult(Type type, std::string data) : m_type(type), m_data(std::move(data))
    {

    }

    ToolResult ToolResult::text(std::string text)
    {
        return {Type::Text, std::move(text)};
    }

    ToolResult ToolResult::png(std::span<const uint8_t> bytes)
    {
        return {Type::Png, encodeBase64(bytes)};
    }

    ToolResult ToolResult::error(std::string message)
    {
        return {Type::Error, std::move(message)};
    }

    ToolResult ToolResult::deferred(Poll poll)
    {
        ToolResult result{Type::Deferred, {}};
        result.m_poll = std::move(poll);
        return result;
    }

    ToolResult::Type ToolResult::getType() const
    {
        return m_type;
    }

    const std::string& ToolResult::getData() const
    {
        return m_data;
    }

    std::optional<ToolResult> ToolResult::poll() const
    {
        if(!m_poll)
            return *this;

        return m_poll();
    }
} //namespace vlx::editor::tools
