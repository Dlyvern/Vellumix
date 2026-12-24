#include "vellumix/remote/line_socket.hpp"

#include "vellumix/core/log.hpp"

#include <array>
#include <span>
#include <utility>

namespace vlx::remote
{
    namespace
    {
        constexpr size_t k_chunkSize = 64 * 1024;
        constexpr size_t k_maxReadPerPoll = 8 * 1024 * 1024;
    } //namespace

    LineSocket::LineSocket(std::unique_ptr<net::TcpSocket> socket, size_t maxLineSize) : m_socket(std::move(socket)), m_maxLineSize(maxLineSize)
    {

    }

    void LineSocket::send(std::string_view line)
    {
        if(!isConnected())
            return;

        m_outgoing += line;
        m_outgoing += '\n';
        flush();
    }

    std::optional<std::string> LineSocket::receive()
    {
        if(m_lines.empty())
            return std::nullopt;

        std::string line = std::move(m_lines.front());
        m_lines.pop_front();
        return line;
    }

    void LineSocket::poll()
    {
        if(!isConnected())
            return;

        flush();

        if(m_lines.empty())
            read();
    }

    bool LineSocket::hasUnsentData() const
    {
        return isConnected() && !m_outgoing.empty();
    }

    bool LineSocket::isConnected() const
    {
        return m_socket && m_socket->isConnected();
    }

    void LineSocket::flush()
    {
        while(m_sent < m_outgoing.size())
        {
            const auto left = std::as_bytes(std::span(m_outgoing)).subspan(m_sent);
            size_t sent = 0;

            if(m_socket->send(left, sent) != net::SocketStatus::Done)
                return;

            m_sent += sent;
        }

        m_outgoing.clear();
        m_sent = 0;
    }

    void LineSocket::read()
    {
        std::array<std::byte, k_chunkSize> chunk;
        size_t total = 0;

        while(total < k_maxReadPerPoll)
        {
            size_t received = 0;

            if(m_socket->receive(chunk, received) != net::SocketStatus::Done)
                break;

            m_incoming.append(reinterpret_cast<const char*>(chunk.data()), received);
            total += received;
        }

        splitLines();

        if(m_incoming.size() > m_maxLineSize)
        {
            VLX_WARN("Remote line is longer than {} bytes, closing the connection", m_maxLineSize);
            m_incoming.clear();
            m_searched = 0;
            m_socket.reset();
        }
    }

    void LineSocket::splitLines()
    {
        size_t start = 0;
        size_t end = m_incoming.find('\n', m_searched);

        while(end != std::string::npos)
        {
            std::string line = m_incoming.substr(start, end - start);

            if(!line.empty() && line.back() == '\r')
                line.pop_back();

            if(!line.empty())
                m_lines.push_back(std::move(line));

            start = end + 1;
            end = m_incoming.find('\n', start);
        }

        m_incoming.erase(0, start);
        m_searched = m_incoming.size();
    }
} //namespace vlx::remote
