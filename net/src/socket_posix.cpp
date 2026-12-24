#include "socket_platform.hpp"

#include <arpa/inet.h>
#include <cerrno>
#include <fcntl.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <poll.h>
#include <sys/socket.h>
#include <unistd.h>

#include <algorithm>
#include <climits>
#include <cstring>
#include <system_error>

namespace vlx::net::native
{
    namespace
    {
        int toSocket(SocketHandle socket)
        {
            return static_cast<int>(socket);
        }

        sockaddr_in makeAddress(IpAddress address, uint16_t port)
        {
            sockaddr_in result{};
            result.sin_family = AF_INET;
            result.sin_port = htons(port);
            std::memcpy(&result.sin_addr, address.bytes.data(), address.bytes.size());

            return result;
        }

        void closeKeepingError(int socket)
        {
            const int error = errno;
            ::close(socket);
            errno = error;
        }

        bool configure(int socket)
        {
            const int flags = fcntl(socket, F_GETFL, 0);

            if(flags == -1 || fcntl(socket, F_SETFL, flags | O_NONBLOCK) == -1)
                return false;

            if(fcntl(socket, F_SETFD, FD_CLOEXEC) == -1)
                return false;

            const int noDelay = 1;
            return setsockopt(socket, IPPROTO_TCP, TCP_NODELAY, &noDelay, sizeof(noDelay)) == 0;
        }

        SocketStatus getErrorStatus()
        {
            if(errno == EAGAIN || errno == EWOULDBLOCK || errno == EINPROGRESS || errno == EINTR)
                return SocketStatus::NotReady;

            switch(errno)
            {
                case ECONNRESET:
                case ECONNABORTED:
                case ECONNREFUSED:
                case ENETRESET:
                case ENOTCONN:
                case EPIPE:
                case ETIMEDOUT:
                    return SocketStatus::Disconnected;
                default:
                    return SocketStatus::Error;
            }
        }
    } //namespace

    SocketHandle open()
    {
        const int socket = ::socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);

        if(socket == -1)
            return k_invalidSocket;

        if(!configure(socket))
        {
            closeKeepingError(socket);
            return k_invalidSocket;
        }

        return static_cast<SocketHandle>(socket);
    }

    void close(SocketHandle socket)
    {
        if(socket != k_invalidSocket)
            closeKeepingError(toSocket(socket));
    }

    bool listen(SocketHandle socket, IpAddress address, uint16_t port)
    {
        const int reuse = 1;

        if(setsockopt(toSocket(socket), SOL_SOCKET, SO_REUSEADDR, &reuse, sizeof(reuse)) != 0)
            return false;

        const sockaddr_in local = makeAddress(address, port);

        if(::bind(toSocket(socket), reinterpret_cast<const sockaddr*>(&local), sizeof(local)) != 0)
            return false;

        return ::listen(toSocket(socket), SOMAXCONN) == 0;
    }

    uint16_t getLocalPort(SocketHandle socket)
    {
        sockaddr_in local{};
        socklen_t size = sizeof(local);

        if(getsockname(toSocket(socket), reinterpret_cast<sockaddr*>(&local), &size) != 0)
            return 0;

        return ntohs(local.sin_port);
    }

    SocketStatus accept(SocketHandle listener, SocketHandle& client)
    {
        const int socket = ::accept(toSocket(listener), nullptr, nullptr);

        if(socket == -1)
        {
            const SocketStatus status = getErrorStatus();
            return status == SocketStatus::Disconnected ? SocketStatus::NotReady : status;
        }

        if(!configure(socket))
        {
            closeKeepingError(socket);
            return SocketStatus::Error;
        }

        client = static_cast<SocketHandle>(socket);
        return SocketStatus::Done;
    }

    SocketStatus connect(SocketHandle socket, IpAddress address, uint16_t port, std::chrono::milliseconds timeout)
    {
        const sockaddr_in remote = makeAddress(address, port);

        if(::connect(toSocket(socket), reinterpret_cast<const sockaddr*>(&remote), sizeof(remote)) == 0)
            return SocketStatus::Done;

        if(const SocketStatus status = getErrorStatus(); status != SocketStatus::NotReady)
            return status;

        using Clock = std::chrono::steady_clock;

        const auto milliseconds = std::clamp<long long>(timeout.count(), 0, INT_MAX);
        const auto deadline = Clock::now() + std::chrono::milliseconds(milliseconds);

        pollfd waiting{};
        waiting.fd = toSocket(socket);
        waiting.events = POLLOUT;

        int ready = ::poll(&waiting, 1, static_cast<int>(milliseconds));

        while(ready == -1 && errno == EINTR)
        {
            const auto left = std::chrono::duration_cast<std::chrono::milliseconds>(deadline - Clock::now()).count();
            ready = ::poll(&waiting, 1, static_cast<int>(std::clamp<long long>(left, 0, INT_MAX)));
        }

        if(ready == -1)
            return SocketStatus::Error;

        if(ready == 0)
            return SocketStatus::NotReady;

        int error = 0;
        socklen_t size = sizeof(error);

        if(getsockopt(toSocket(socket), SOL_SOCKET, SO_ERROR, &error, &size) != 0)
            return SocketStatus::Error;

        if(error == 0)
            return SocketStatus::Done;

        errno = error;
        return getErrorStatus();
    }

    SocketStatus send(SocketHandle socket, std::span<const std::byte> data, size_t& sent)
    {
        const ssize_t result = ::send(toSocket(socket), data.data(), data.size(), MSG_NOSIGNAL);

        if(result == -1)
            return getErrorStatus();

        sent = static_cast<size_t>(result);
        return SocketStatus::Done;
    }

    SocketStatus receive(SocketHandle socket, std::span<std::byte> buffer, size_t& received)
    {
        const ssize_t result = ::recv(toSocket(socket), buffer.data(), buffer.size(), 0);

        if(result == -1)
            return getErrorStatus();

        if(result == 0)
            return SocketStatus::Disconnected;

        received = static_cast<size_t>(result);
        return SocketStatus::Done;
    }

    std::string getLastError()
    {
        return std::system_category().message(errno);
    }
} //namespace vlx::net::native
