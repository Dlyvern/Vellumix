#include "stdin_reader.hpp"

#include <iostream>
#include <utility>

namespace vlx::bridge
{
    StdinReader::StdinReader() : m_thread(&StdinReader::readLines, this)
    {

    }

    StdinReader::~StdinReader()
    {
        m_thread.join();
    }

    std::optional<std::string> StdinReader::receive(std::chrono::milliseconds timeout)
    {
        std::unique_lock lock(m_mutex);

        m_changed.wait_for(lock, timeout, [this]
        {
            return !m_lines.empty() || m_closed;
        });

        if(m_lines.empty())
            return std::nullopt;

        std::string line = std::move(m_lines.front());
        m_lines.pop_front();
        return line;
    }

    bool StdinReader::isClosed() const
    {
        const std::lock_guard lock(m_mutex);
        return m_closed && m_lines.empty();
    }

    void StdinReader::readLines()
    {
        std::string line;

        while(std::getline(std::cin, line))
        {
            if(!line.empty() && line.back() == '\r')
                line.pop_back();

            if(line.empty())
                continue;

            const std::lock_guard lock(m_mutex);
            m_lines.push_back(std::move(line));
            m_changed.notify_one();
        }

        const std::lock_guard lock(m_mutex);
        m_closed = true;
        m_changed.notify_one();
    }
} //namespace vlx::bridge
