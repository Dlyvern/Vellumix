#ifndef VLX_BRIDGE_STDIN_READER_HPP
#define VLX_BRIDGE_STDIN_READER_HPP

#include <chrono>
#include <condition_variable>
#include <deque>
#include <mutex>
#include <optional>
#include <string>
#include <thread>

namespace vlx::bridge
{
    class StdinReader
    {
    public:
        StdinReader();
        ~StdinReader();
        StdinReader(const StdinReader&) = delete;
        StdinReader& operator=(const StdinReader&) = delete;

        std::optional<std::string> receive(std::chrono::milliseconds timeout);
        bool isClosed() const;

    private:
        void readLines();

        mutable std::mutex m_mutex;
        std::condition_variable m_changed;
        std::deque<std::string> m_lines;
        bool m_closed{false};
        std::thread m_thread;
    };
} //namespace vlx::bridge

#endif //VLX_BRIDGE_STDIN_READER_HPP
