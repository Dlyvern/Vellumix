#ifndef VLX_NET_TCP_LISTENER_HPP
#define VLX_NET_TCP_LISTENER_HPP

#include "vellumix/net/ip_address.hpp"
#include "vellumix/net/tcp_socket.hpp"

#include <cstdint>
#include <memory>

namespace vlx::net
{
    class TcpListener
    {
    public:
        static std::unique_ptr<TcpListener> create(IpAddress address, uint16_t port);
        ~TcpListener();
        TcpListener(const TcpListener&) = delete;
        TcpListener& operator=(const TcpListener&) = delete;

        [[nodiscard]] std::unique_ptr<TcpSocket> accept();

        uint16_t getPort() const;

    private:
        struct Impl;
        explicit TcpListener(std::unique_ptr<Impl> impl);
        std::unique_ptr<Impl> m_impl;
    };
} //namespace vlx::net

#endif //VLX_NET_TCP_LISTENER_HPP
