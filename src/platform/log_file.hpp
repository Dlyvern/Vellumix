#ifndef VLX_PLATFORM_LOG_FILE_HPP
#define VLX_PLATFORM_LOG_FILE_HPP

#include "crash_report.hpp"
#include "raw_file.hpp"

#include "vellumix/core/log_receiver.hpp"

#include <atomic>
#include <cstdint>
#include <filesystem>
#include <string>
#include <string_view>

namespace vlx::platform
{
    class LogFile
    {
    public:
        explicit LogFile(const CrashReport& report);

        bool create(const std::filesystem::path& path);

        void write(const core::LogMessage& message);
        void append(std::string_view text);
        void updateGraphicsCard();

    private:
        static constexpr uint64_t k_maxSize = 32ull * 1024 * 1024;
        static constexpr size_t k_graphicsLineSize = 180;

        void appendGraphicsLines(TextBuffer& out) const;

        const CrashReport& m_report;
        RawFile m_file;
        std::string m_text;
        std::atomic<uint64_t> m_size{0};
        uint64_t m_graphicsLines{0};
        bool m_full{false};
    };
} //namespace vlx::platform

#endif //VLX_PLATFORM_LOG_FILE_HPP
