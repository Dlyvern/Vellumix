#include "vellumix/net/tcp_listener.hpp"

#include "socket_platform.hpp"
#include "tcp_socket_impl.hpp"

#include "vellumix/core/log.hpp"

#include <utility>

namespace vlx::net
{
    struct TcpListener::Impl
    {
        native::SocketHandle socket{native::k_invalidSocket};
        uint16_t port{0};
    };

    std::unique_ptr<TcpListener> TcpListener::create(IpAddress address, uint16_t port)
    {
        auto impl = std::make_unique<Impl>();
        impl->socket = native::open();

        if(impl->socket == native::k_invalidSocket)
        {
            VLX_ERROR("Failed to open socket: {}", native::getLastError());
            return nullptr;
        }

        if(!native::listen(impl->socket, address, port))
        {
            VLX_ERROR("Failed to listen on {}:{}: {}", address.toString(), port, native::getLastError());
            native::close(impl->socket);
            return nullptr;
        }

        impl->port = native::getLocalPort(impl->socket);

        return std::unique_ptr<TcpListener>(new TcpListener(std::move(impl)));
    }

    TcpListener::TcpListener(std::unique_ptr<Impl> impl) : m_impl(std::move(impl))
    {

    }

    TcpListener::~TcpListener()
    {
        native::close(m_impl->socket);
    }

    std::unique_ptr<TcpSocket> TcpListener::accept()
    {
        native::SocketHandle client{native::k_invalidSocket};
        const SocketStatus status = native::accept(m_impl->socket, client);

        if(status == SocketStatus::Error)
            VLX_ERROR("Failed to accept connection: {}", native::getLastError());

        if(status != SocketStatus::Done)
            return nullptr;

        auto impl = std::make_unique<TcpSocket::Impl>();
        impl->socket = client;
        impl->connected = true;

        return std::unique_ptr<TcpSocket>(new TcpSocket(std::move(impl)));
    }

    uint16_t TcpListener::getPort() const
    {
        return m_impl->port;
    }
} //namespace vlx::net
