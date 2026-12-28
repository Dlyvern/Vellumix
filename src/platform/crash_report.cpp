#include "crash_report.hpp"

#include "system_info.hpp"

#include "vellumix/core/path.hpp"

#include <algorithm>

namespace vlx::platform
{
    namespace
    {
        constexpr std::string_view k_unknown = "unknown";
        constexpr std::string_view k_notStarted = "not started yet";
        constexpr std::string_view k_sourceDirectory = VLX_SOURCE_DIR "/";
        constexpr size_t k_functionColumn = 4;
        constexpr size_t k_fileColumn = 48;
        constexpr size_t k_messageColumn = 21;
        constexpr std::chrono::seconds k_lastErrorAge{1};

        void appendDuration(TextBuffer& out, std::chrono::seconds duration)
        {
            const auto append = [&out](uint64_t value, std::string_view unit)
            {
                out.appendNumber(value).append(" ").append(unit).append(value == 1 ? "" : "s");
            };

            const uint64_t seconds = static_cast<uint64_t>(std::max<int64_t>(duration.count(), 0));

            if(seconds < 60)
            {
                append(seconds, "second");
                return;
            }

            if(seconds >= 3600)
            {
                append(seconds / 3600, "hour");
                out.append(" ");
            }

            append(seconds / 60 % 60, "minute");
        }
    } //namespace

    void CrashReport::start(std::string_view program, std::string_view version)
    {
        m_program.set(program);
        m_version.set(version);
        m_system.set(getSystemName());
        m_processor.set(getProcessorName());
        m_memory = getSystemMemory();
        m_mainThread = getThreadId();
        m_buildTime = getBuildTime();
        m_startTime = std::chrono::system_clock::now();
        m_clock.setUtcOffset(getUtcOffset());
        m_privatePaths.setHome(core::toUtf8(getHomeDirectory()));
    }

    void CrashReport::setGraphicsCard(std::string_view name, std::string_view driver)
    {
        m_graphicsCard.set(name);
        m_driver.set(driver);
    }

    void CrashReport::setLine(std::string_view name, std::string_view value)
    {
        bool isFull = false;

        {
            const std::lock_guard lock(m_lineMutex);
            const size_t index = findLine(name);

            if(index < k_maxLines)
            {
                m_lines[index].name.set(name);
                m_lines[index].value.set(value);
                m_lineCount = std::max(m_lineCount.load(), index + 1);
            }
            else
                isFull = true;
        }

        if(isFull)
            VLX_WARN("The crash report has room for {} lines, \"{}\" is left out", k_maxLines, name);
    }

    void CrashReport::removeLine(std::string_view name)
    {
        const std::lock_guard lock(m_lineMutex);
        const size_t count = m_lineCount;
        const size_t index = findLine(name);

        if(index >= count)
            return;

        std::move(m_lines.begin() + static_cast<std::ptrdiff_t>(index) + 1, m_lines.begin() + static_cast<std::ptrdiff_t>(count), m_lines.begin() + static_cast<std::ptrdiff_t>(index));
        m_lineCount = count - 1;
    }

    void CrashReport::addMessage(const core::LogMessage& message)
    {
        const uint64_t number = m_messageCount + 1;
        Message& slot = m_messages[number % k_maxMessages];

        slot.number = 0;
        slot.time = message.time;
        slot.level = message.level;
        slot.thread = getThreadId();
        slot.text.set(message.text);
        slot.number = number;

        m_messageCount = number;
    }

    const LocalClock& CrashReport::getClock() const
    {
        return m_clock;
    }

    const PrivatePaths& CrashReport::getPrivatePaths() const
    {
        return m_privatePaths;
    }

    std::chrono::system_clock::time_point CrashReport::getStartTime() const
    {
        return m_startTime;
    }

    void CrashReport::appendTitle(TextBuffer& out) const
    {
        out.append(m_program.get());

        if(!m_version.isEmpty())
            out.append(" ").append(m_version.get());
    }

    void CrashReport::appendComputer(TextBuffer& out) const
    {
#ifdef VLX_DEBUG
        out.append("Build: Debug, ");
#else
        out.append("Build: Release, ");
#endif

        m_clock.appendDate(out, m_buildTime);
        out.append(" ");
        m_clock.appendTime(out, m_buildTime);

        constexpr uint64_t k_gigabyte = 1024ull * 1024 * 1024;

        out.append("\nSystem: ").append(m_system.isEmpty() ? k_unknown : m_system.get());
        out.append("\nProcessor: ").append(m_processor.isEmpty() ? k_unknown : m_processor.get());
        out.append("\nMemory: ").appendNumber((m_memory + k_gigabyte / 2) / k_gigabyte).append(" GB\n");
    }

    void CrashReport::appendGraphicsCard(TextBuffer& out) const
    {
        out.append("Graphics card: ").append(m_graphicsCard.isEmpty() ? k_notStarted : m_graphicsCard.get());
    }

    void CrashReport::appendDriver(TextBuffer& out) const
    {
        out.append("Driver: ").append(m_driver.isEmpty() ? k_notStarted : m_driver.get());
    }

    void CrashReport::appendMessageStart(TextBuffer& out, std::chrono::system_clock::time_point time, core::LogLevel level) const
    {
        m_clock.appendTime(out, time);
        m_clock.appendMilliseconds(out, time);
        out.append("  ").append(core::getLogLevelName(level)).padTo(k_messageColumn);
    }

    void CrashReport::write(const Crash& crash, TextBuffer& out) const
    {
        appendTitle(out);
        out.append(" crashed\n");

        appendWhat(crash, out);
        appendFrames(crash, out);
        appendLines(out);

        out.append("\nCOMPUTER\n");
        appendComputer(out);
        appendGraphicsCard(out);
        out.append("\n");
        appendDriver(out);
        out.append("\n");

        appendMessages(out);
    }

    const CrashReport::Message* CrashReport::findMessage(uint64_t number) const
    {
        const Message& message = m_messages[number % k_maxMessages];
        return number > 0 && message.number == number ? &message : nullptr;
    }

    size_t CrashReport::findLine(std::string_view name) const
    {
        size_t index = 0;

        while(index < m_lineCount && m_lines[index].name.get() != name)
            ++index;

        return index;
    }

    void CrashReport::appendWhat(const Crash& crash, TextBuffer& out) const
    {
        out.append("\nWHAT HAPPENED\n");
        appendIndented(crash.what.get(), out, 0);
        out.append("\n");

        const Message* const last = findMessage(m_messageCount);

        if(last && last->level == core::LogLevel::Error && last->thread == crash.thread && crash.time - last->time < k_lastErrorAge)
        {
            out.append("Last error: ");
            appendIndented(last->text.get(), out, 0);
            out.append("\n");
        }

        out.append("Time: ");
        m_clock.appendDate(out, crash.time);
        out.append(" ");
        m_clock.appendTime(out, crash.time);
        out.append(", ");
        appendDuration(out, std::chrono::floor<std::chrono::seconds>(crash.time - m_startTime));
        out.append(" after the start\nThread: ");

        if(crash.thread == m_mainThread)
            out.append("main\n");
        else
            out.append("not the main one, number ").appendNumber(crash.thread).append("\n");

        if(!crash.dumpFile.isEmpty())
            out.append("Crash dump for Visual Studio: ").append(crash.dumpFile.get()).append("\n");
    }

    void CrashReport::appendFrames(const Crash& crash, TextBuffer& out) const
    {
        out.append("\nFUNCTIONS (the crash is at the top)\n");

        if(!crash.note.isEmpty())
            out.append(crash.note.get()).append("\n");

        const auto isSame = [](const CrashFrame& a, const CrashFrame& b)
        {
            return a.address == b.address && a.line == b.line && a.function.get() == b.function.get();
        };

        const size_t count = std::min(crash.frameCount, Crash::k_maxFrames);
        size_t next = 0;

        for(size_t i = 0; i < count; i = next)
        {
            const CrashFrame& frame = crash.frames[i];

            for(next = i + 1; next < count && isSame(frame, crash.frames[next]);)
                ++next;

            out.append(i < 9 ? " " : "").appendNumber(i + 1).append(" ").padTo(k_functionColumn);

            if(!frame.function.isEmpty())
                out.append(frame.function.get());
            else if(!frame.module.isEmpty())
                out.append(frame.module.get()).append(" + ").appendHex(frame.moduleOffset);
            else
                out.appendHex(frame.address);

            if(!frame.file.isEmpty())
            {
                out.append("  ").padTo(k_fileColumn);
                appendFile(frame.file.get(), out);
                out.append(":").appendNumber(frame.line);
            }

            out.append("\n");

            if(const size_t repeats = next - i - 1; repeats > 0)
                out.padTo(k_functionColumn).append("the same again, ").appendNumber(repeats).append(repeats == 1 ? " time\n" : " times\n");
        }

        if(count == 0)
            out.append("The functions could not be read.\n");
        else if(count == Crash::k_maxFrames)
            out.append("The list ends after ").appendNumber(count).append(" functions.\n");
    }

    void CrashReport::appendFile(std::string_view file, TextBuffer& out) const
    {
        const size_t root = matchPath(file, 0, k_sourceDirectory);

        if(root == 0)
        {
            m_privatePaths.appendHidden(out, file);
            return;
        }

        for(size_t i = root; i < file.size(); ++i)
            out.append(file[i] == '\\' ? "/" : file.substr(i, 1));
    }

    void CrashReport::appendLines(TextBuffer& out) const
    {
        const size_t count = std::min(m_lineCount.load(), k_maxLines);

        if(count == 0)
            return;

        out.append("\nPROGRAM\n");

        for(size_t i = 0; i < count; ++i)
        {
            m_privatePaths.appendHidden(out, m_lines[i].name.get());
            out.append(": ");
            appendIndented(m_lines[i].value.get(), out, 0);
            out.append("\n");
        }
    }

    void CrashReport::appendMessages(TextBuffer& out) const
    {
        out.append("\nLAST MESSAGES\n");

        const uint64_t count = m_messageCount;

        for(uint64_t number = count - std::min<uint64_t>(count, k_maxMessages) + 1; number <= count; ++number)
        {
            const Message* const message = findMessage(number);

            if(!message)
                continue;

            appendMessageStart(out, message->time, message->level);
            appendIndented(message->text.get(), out, k_messageColumn);
            out.append("\n");
        }
    }

    void CrashReport::appendIndented(std::string_view text, TextBuffer& out, size_t column) const
    {
        while(!text.empty() && text.back() == '\n')
            text.remove_suffix(1);

        while(true)
        {
            const size_t newLine = text.find('\n');
            m_privatePaths.appendHidden(out, text.substr(0, newLine));

            if(newLine == std::string_view::npos)
                return;

            out.append("\n").padTo(column);
            text.remove_prefix(newLine + 1);
        }
    }
} //namespace vlx::platform
