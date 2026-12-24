#ifndef VLX_NET_SOCKET_PLATFORM_HPP
#define VLX_NET_SOCKET_PLATFORM_HPP

#include "vellumix/net/ip_address.hpp"
#include "vellumix/net/tcp_socket.hpp"

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string>

namespace vlx::net::native
{
    using SocketHandle = std::uintptr_t;

    inline constexpr SocketHandle k_invalidSocket = ~SocketHandle{0};

    SocketHandle open();
    void close(SocketHandle socket);

    bool listen(SocketHandle socket, IpAddress address, uint16_t port);
    uint16_t getLocalPort(SocketHandle socket);

    SocketStatus accept(SocketHandle listener, SocketHandle& client);
    SocketStatus connect(SocketHandle socket, IpAddress address, uint16_t port, std::chrono::milliseconds timeout);
    SocketStatus send(SocketHandle socket, std::span<const std::byte> data, size_t& sent);
    SocketStatus receive(SocketHandle socket, std::span<std::byte> buffer, size_t& received);

    std::string getLastError();
} //namespace vlx::net::native

#endif //VLX_NET_SOCKET_PLATFORM_HPP
