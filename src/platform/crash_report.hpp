#ifndef VLX_PLATFORM_CRASH_REPORT_HPP
#define VLX_PLATFORM_CRASH_REPORT_HPP

#include "local_clock.hpp"
#include "private_paths.hpp"
#include "text_buffer.hpp"

#include "vellumix/core/log_receiver.hpp"

#include <array>
#include <atomic>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <mutex>
#include <string_view>

namespace vlx::platform
{
    struct CrashFrame
    {
        uint64_t address{0};
        uint64_t moduleOffset{0};
        FixedText<64> module;
        FixedText<240> function;
        FixedText<320> file;
        uint32_t line{0};
    };

    struct Crash
    {
        static constexpr size_t k_maxFrames = 64;

        FixedText<640> what;
        std::chrono::system_clock::time_point time;
        uint64_t thread{0};
        std::array<CrashFrame, k_maxFrames> frames;
        size_t frameCount{0};
        FixedText<160> note;
        FixedText<160> dumpFile;
    };

    class CrashReport
    {
    public:
        void start(std::string_view program, std::string_view version);

        void setGraphicsCard(std::string_view name, std::string_view driver);
        void setLine(std::string_view name, std::string_view value);
        void removeLine(std::string_view name);
        void addMessage(const core::LogMessage& message);

        const LocalClock& getClock() const;
        const PrivatePaths& getPrivatePaths() const;
        std::chrono::system_clock::time_point getStartTime() const;

        void appendTitle(TextBuffer& out) const;
        void appendComputer(TextBuffer& out) const;
        void appendGraphicsCard(TextBuffer& out) const;
        void appendDriver(TextBuffer& out) const;
        void appendMessageStart(TextBuffer& out, std::chrono::system_clock::time_point time, core::LogLevel level) const;

        void write(const Crash& crash, TextBuffer& out) const;

    private:
        static constexpr size_t k_maxLines = 32;
        static constexpr size_t k_maxMessages = 40;

        struct Line
        {
            FixedText<48> name;
            FixedText<256> value;
        };

        struct Message
        {
            std::atomic<uint64_t> number{0};
            std::chrono::system_clock::time_point time;
            core::LogLevel level{core::LogLevel::Trace};
            uint64_t thread{0};
            FixedText<480> text;
        };

        const Message* findMessage(uint64_t number) const;
        size_t findLine(std::string_view name) const;

        void appendWhat(const Crash& crash, TextBuffer& out) const;
        void appendFrames(const Crash& crash, TextBuffer& out) const;
        void appendFile(std::string_view file, TextBuffer& out) const;
        void appendLines(TextBuffer& out) const;
        void appendMessages(TextBuffer& out) const;
        void appendIndented(std::string_view text, TextBuffer& out, size_t column) const;

        FixedText<96> m_program;
        FixedText<48> m_version;
        FixedText<96> m_system;
        FixedText<96> m_processor;
        FixedText<160> m_graphicsCard;
        FixedText<160> m_driver;
        uint64_t m_memory{0};
        uint64_t m_mainThread{0};
        std::chrono::system_clock::time_point m_buildTime;
        std::chrono::system_clock::time_point m_startTime;

        LocalClock m_clock;
        PrivatePaths m_privatePaths;

        std::mutex m_lineMutex;
        std::array<Line, k_maxLines> m_lines;
        std::atomic<size_t> m_lineCount{0};

        std::array<Message, k_maxMessages> m_messages;
        std::atomic<uint64_t> m_messageCount{0};
    };
} //namespace vlx::platform

#endif //VLX_PLATFORM_CRASH_REPORT_HPP
