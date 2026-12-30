#ifndef VLX_EDITOR_TOOLS_LOG_HISTORY_HPP
#define VLX_EDITOR_TOOLS_LOG_HISTORY_HPP

#include "vellumix/core/log_receiver.hpp"

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <mutex>
#include <string>
#include <vector>

namespace vlx::editor::tools
{
    class LogHistory
    {
    public:
        static constexpr size_t k_keptMessages = 5000;

        struct Message
        {
            uint32_t number{0};
            float seconds{0.0f};
            core::LogLevel level{core::LogLevel::Info};
            std::string text;
        };

        struct Filter
        {
            uint32_t since{0};
            core::LogLevel lowestLevel{core::LogLevel::Info};
            std::string text;
            size_t limit{100};
        };

        struct Result
        {
            std::vector<Message> messages;
            uint32_t leftOut{0};
            uint32_t forgotten{0};
            uint32_t warnings{0};
            uint32_t errors{0};
            uint32_t next{0};
        };

        LogHistory();
        LogHistory(const LogHistory&) = delete;
        LogHistory& operator=(const LogHistory&) = delete;

        Result read(const Filter& filter) const;

    private:
        void add(const core::LogMessage& message);

        const std::chrono::system_clock::time_point m_start{std::chrono::system_clock::now()};

        mutable std::mutex m_mutex;
        std::deque<Message> m_messages;
        uint32_t m_nextNumber{1};

        core::LogReceiver m_receiver;
    };
} //namespace vlx::editor::tools

#endif //VLX_EDITOR_TOOLS_LOG_HISTORY_HPP
