#ifndef VLX_NET_TCP_SOCKET_HPP
#define VLX_NET_TCP_SOCKET_HPP

#include "vellumix/net/ip_address.hpp"

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <span>

namespace vlx::net
{
    enum class SocketStatus
    {
        Done,
        NotReady,
        Disconnected,
        Error
    };

    class TcpSocket
    {
    public:
        static std::unique_ptr<TcpSocket> connect(IpAddress address, uint16_t port, std::chrono::milliseconds timeout);
        ~TcpSocket();
        TcpSocket(const TcpSocket&) = delete;
        TcpSocket& operator=(const TcpSocket&) = delete;

        [[nodiscard]] SocketStatus send(std::span<const std::byte> data, size_t& sent);
        [[nodiscard]] SocketStatus receive(std::span<std::byte> buffer, size_t& received);

        bool isConnected() const;

    private:
        friend class TcpListener;

        struct Impl;
        explicit TcpSocket(std::unique_ptr<Impl> impl);
        std::unique_ptr<Impl> m_impl;
    };
} //namespace vlx::net

#endif //VLX_NET_TCP_SOCKET_HPP
