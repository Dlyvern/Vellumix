#ifndef VLX_REMOTE_LINE_SOCKET_HPP
#define VLX_REMOTE_LINE_SOCKET_HPP

#include "vellumix/net/tcp_socket.hpp"

#include <cstddef>
#include <deque>
#include <memory>
#include <optional>
#include <string>
#include <string_view>

namespace vlx::remote
{
    class LineSocket
    {
    public:
        LineSocket(std::unique_ptr<net::TcpSocket> socket, size_t maxLineSize);

        void send(std::string_view line);
        std::optional<std::string> receive();

        void poll();

        bool hasUnsentData() const;
        bool isConnected() const;

    private:
        void flush();
        void read();
        void splitLines();

        std::unique_ptr<net::TcpSocket> m_socket;
        size_t m_maxLineSize{0};

        std::string m_outgoing;
        size_t m_sent{0};

        std::string m_incoming;
        size_t m_searched{0};
        std::deque<std::string> m_lines;
    };
} //namespace vlx::remote

#endif //VLX_REMOTE_LINE_SOCKET_HPP
