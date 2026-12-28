#include "log_file.hpp"

#include <array>

namespace vlx::platform
{
    LogFile::LogFile(const CrashReport& report) : m_report(report)
    {

    }

    bool LogFile::create(const std::filesystem::path& path)
    {
        if(!m_file.create(path))
            return false;

        std::array<char, 2048> storage;
        TextBuffer header(storage);

        m_report.appendTitle(header);
        header.append("\nStarted: ");
        m_report.getClock().appendDate(header, m_report.getStartTime());
        header.append(" ");
        m_report.getClock().appendTime(header, m_report.getStartTime());
        header.append("\n");
        m_report.appendComputer(header);

        m_graphicsLines = header.getText().size();
        appendGraphicsLines(header);
        header.append("\n");

        append(header.getText());
        return true;
    }

    void LogFile::write(const core::LogMessage& message)
    {
        if(m_full)
            return;

        std::array<char, 64> storage;
        TextBuffer start(storage);
        m_report.appendMessageStart(start, message.time, message.level);

        std::string_view text = message.text;

        while(!text.empty() && text.back() == '\n')
            text.remove_suffix(1);

        m_text.clear();

        while(true)
        {
            const size_t newLine = text.find('\n');

            m_text.append(start.getText());
            m_report.getPrivatePaths().appendHidden(m_text, text.substr(0, newLine));
            m_text.append("\n");

            if(newLine == std::string_view::npos)
                break;

            text.remove_prefix(newLine + 1);
        }

        if(m_size + m_text.size() > k_maxSize)
        {
            m_full = true;
            m_text.assign(start.getText()).append("This file is full, later messages are missing here\n");
        }

        append(m_text);
    }

    void LogFile::append(std::string_view text)
    {
        m_file.writeAt(m_size.fetch_add(text.size()), text);
    }

    void LogFile::updateGraphicsCard()
    {
        std::array<char, 2 * k_graphicsLineSize> storage;
        TextBuffer lines(storage);
        appendGraphicsLines(lines);

        m_file.writeAt(m_graphicsLines, lines.getText());
    }

    void LogFile::appendGraphicsLines(TextBuffer& out) const
    {
        m_report.appendGraphicsCard(out);
        out.padTo(k_graphicsLineSize - 1).append("\n");

        m_report.appendDriver(out);
        out.padTo(k_graphicsLineSize - 1).append("\n");
    }
} //namespace vlx::platform
