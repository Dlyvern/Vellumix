#ifndef VLX_NET_TCP_SOCKET_IMPL_HPP
#define VLX_NET_TCP_SOCKET_IMPL_HPP

#include "socket_platform.hpp"

#include "vellumix/net/tcp_socket.hpp"

namespace vlx::net
{
    struct TcpSocket::Impl
    {
        native::SocketHandle socket{native::k_invalidSocket};
        bool connected{false};
    };
} //namespace vlx::net

#endif //VLX_NET_TCP_SOCKET_IMPL_HPP
