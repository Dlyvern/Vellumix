#include "tools/log_history.hpp"

#include "vellumix/core/text.hpp"

#include <algorithm>

namespace vlx::editor::tools
{
    LogHistory::LogHistory() : m_receiver([this](const core::LogMessage& message) { add(message); })
    {

    }

    LogHistory::Result LogHistory::read(const Filter& filter) const
    {
        const std::lock_guard lock(m_mutex);

        const uint32_t firstNumber = m_nextNumber - static_cast<uint32_t>(m_messages.size());
        const uint32_t since = std::max(filter.since, 1u);

        Result result;
        result.next = m_nextNumber;
        result.forgotten = firstNumber > since ? firstNumber - since : 0;

        for(auto message = m_messages.rbegin(); message != m_messages.rend() && message->number >= since; ++message)
        {
            if(message->level == core::LogLevel::Warn)
                ++result.warnings;
            else if(message->level == core::LogLevel::Error)
                ++result.errors;

            if(message->level < filter.lowestLevel || !core::containsIgnoreCase(message->text, filter.text))
                continue;

            if(result.messages.size() < filter.limit)
                result.messages.push_back(*message);
            else
                ++result.leftOut;
        }

        std::ranges::reverse(result.messages);
        return result;
    }

    void LogHistory::add(const core::LogMessage& message)
    {
        const std::lock_guard lock(m_mutex);

        if(m_messages.size() == k_keptMessages)
            m_messages.pop_front();

        m_messages.push_back({m_nextNumber++, std::chrono::duration<float>(message.time - m_start).count(), message.level, std::string(message.text)});
    }
} //namespace vlx::editor::tools
