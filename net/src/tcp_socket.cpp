#include "vellumix/net/tcp_socket.hpp"

#include "tcp_socket_impl.hpp"

#include "vellumix/core/log.hpp"

#include <utility>

namespace vlx::net
{
    std::unique_ptr<TcpSocket> TcpSocket::connect(IpAddress address, uint16_t port, std::chrono::milliseconds timeout)
    {
        auto impl = std::make_unique<Impl>();
        impl->socket = native::open();

        if(impl->socket == native::k_invalidSocket)
        {
            VLX_ERROR("Failed to open socket: {}", native::getLastError());
            return nullptr;
        }

        const SocketStatus status = native::connect(impl->socket, address, port, timeout);

        if(status == SocketStatus::Error)
            VLX_ERROR("Failed to connect to {}:{}: {}", address.toString(), port, native::getLastError());

        impl->connected = status == SocketStatus::Done;

        auto socket = std::unique_ptr<TcpSocket>(new TcpSocket(std::move(impl)));

        if(!socket->isConnected())
            return nullptr;

        return socket;
    }

    TcpSocket::TcpSocket(std::unique_ptr<Impl> impl) : m_impl(std::move(impl))
    {

    }

    TcpSocket::~TcpSocket()
    {
        native::close(m_impl->socket);
    }

    SocketStatus TcpSocket::send(std::span<const std::byte> data, size_t& sent)
    {
        sent = 0;

        if(!m_impl->connected)
            return SocketStatus::Disconnected;

        if(data.empty())
            return SocketStatus::Done;

        const SocketStatus status = native::send(m_impl->socket, data, sent);

        if(status == SocketStatus::Error)
            VLX_ERROR("Failed to send: {}", native::getLastError());

        if(status == SocketStatus::Error || status == SocketStatus::Disconnected)
            m_impl->connected = false;

        return status;
    }

    SocketStatus TcpSocket::receive(std::span<std::byte> buffer, size_t& received)
    {
        received = 0;

        if(!m_impl->connected)
            return SocketStatus::Disconnected;

        if(buffer.empty())
            return SocketStatus::Done;

        const SocketStatus status = native::receive(m_impl->socket, buffer, received);

        if(status == SocketStatus::Error)
            VLX_ERROR("Failed to receive: {}", native::getLastError());

        if(status == SocketStatus::Error || status == SocketStatus::Disconnected)
            m_impl->connected = false;

        return status;
    }

    bool TcpSocket::isConnected() const
    {
        return m_impl->connected;
    }
} //namespace vlx::net
