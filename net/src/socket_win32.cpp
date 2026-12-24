#include "socket_platform.hpp"

#ifndef NOMINMAX
#define NOMINMAX
#endif

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif

#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>

#include <algorithm>
#include <climits>
#include <cstring>
#include <system_error>

namespace vlx::net::native
{
    namespace
    {
        SOCKET toSocket(SocketHandle socket)
        {
            return static_cast<SOCKET>(socket);
        }

        sockaddr_in makeAddress(IpAddress address, uint16_t port)
        {
            sockaddr_in result{};
            result.sin_family = AF_INET;
            result.sin_port = htons(port);
            std::memcpy(&result.sin_addr, address.bytes.data(), address.bytes.size());

            return result;
        }

        bool startup()
        {
            WSADATA data{};
            const int error = WSAStartup(MAKEWORD(2, 2), &data);

            if(error != 0)
                WSASetLastError(error);

            return error == 0;
        }

        void closeKeepingError(SOCKET socket)
        {
            const int error = WSAGetLastError();

            if(socket != INVALID_SOCKET)
                closesocket(socket);

            WSACleanup();
            WSASetLastError(error);
        }

        bool configure(SOCKET socket)
        {
            u_long nonBlocking = 1;

            if(ioctlsocket(socket, FIONBIO, &nonBlocking) != 0)
                return false;

            const BOOL noDelay = TRUE;

            if(setsockopt(socket, IPPROTO_TCP, TCP_NODELAY, reinterpret_cast<const char*>(&noDelay), sizeof(noDelay)) != 0)
                return false;

            SetHandleInformation(reinterpret_cast<HANDLE>(socket), HANDLE_FLAG_INHERIT, 0);

            return true;
        }

        SocketStatus getErrorStatus()
        {
            switch(WSAGetLastError())
            {
                case WSAEWOULDBLOCK:
                    return SocketStatus::NotReady;
                case WSAECONNRESET:
                case WSAECONNABORTED:
                case WSAECONNREFUSED:
                case WSAENETRESET:
                case WSAENOTCONN:
                case WSAESHUTDOWN:
                case WSAETIMEDOUT:
                    return SocketStatus::Disconnected;
                default:
                    return SocketStatus::Error;
            }
        }

        int clampSize(size_t size)
        {
            return static_cast<int>(std::min(size, static_cast<size_t>(INT_MAX)));
        }
    } //namespace

    SocketHandle open()
    {
        if(!startup())
            return k_invalidSocket;

        const SOCKET socket = ::socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);

        if(socket == INVALID_SOCKET || !configure(socket))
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
        const BOOL exclusive = TRUE;

        if(setsockopt(toSocket(socket), SOL_SOCKET, SO_EXCLUSIVEADDRUSE, reinterpret_cast<const char*>(&exclusive), sizeof(exclusive)) != 0)
            return false;

        const sockaddr_in local = makeAddress(address, port);

        if(::bind(toSocket(socket), reinterpret_cast<const sockaddr*>(&local), sizeof(local)) != 0)
            return false;

        return ::listen(toSocket(socket), SOMAXCONN) == 0;
    }

    uint16_t getLocalPort(SocketHandle socket)
    {
        sockaddr_in local{};
        int size = sizeof(local);

        if(getsockname(toSocket(socket), reinterpret_cast<sockaddr*>(&local), &size) != 0)
            return 0;

        return ntohs(local.sin_port);
    }

    SocketStatus accept(SocketHandle listener, SocketHandle& client)
    {
        const SOCKET socket = ::accept(toSocket(listener), nullptr, nullptr);

        if(socket == INVALID_SOCKET)
        {
            const SocketStatus status = getErrorStatus();
            return status == SocketStatus::Disconnected ? SocketStatus::NotReady : status;
        }

        if(!startup())
        {
            const int error = WSAGetLastError();
            closesocket(socket);
            WSASetLastError(error);
            return SocketStatus::Error;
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

        fd_set writable;
        FD_ZERO(&writable);
        FD_SET(toSocket(socket), &writable);

        fd_set failed;
        FD_ZERO(&failed);
        FD_SET(toSocket(socket), &failed);

        const long long milliseconds = std::clamp<long long>(timeout.count(), 0, INT_MAX);

        timeval wait{};
        wait.tv_sec = static_cast<long>(milliseconds / 1000);
        wait.tv_usec = static_cast<long>((milliseconds % 1000) * 1000);

        const int ready = select(0, nullptr, &writable, &failed, &wait);

        if(ready == SOCKET_ERROR)
            return SocketStatus::Error;

        if(ready == 0)
            return SocketStatus::NotReady;

        int error = 0;
        int size = sizeof(error);

        if(getsockopt(toSocket(socket), SOL_SOCKET, SO_ERROR, reinterpret_cast<char*>(&error), &size) != 0)
            return SocketStatus::Error;

        if(error == 0)
            return SocketStatus::Done;

        WSASetLastError(error);
        return getErrorStatus();
    }

    SocketStatus send(SocketHandle socket, std::span<const std::byte> data, size_t& sent)
    {
        const int result = ::send(toSocket(socket), reinterpret_cast<const char*>(data.data()), clampSize(data.size()), 0);

        if(result == SOCKET_ERROR)
            return getErrorStatus();

        sent = static_cast<size_t>(result);
        return SocketStatus::Done;
    }

    SocketStatus receive(SocketHandle socket, std::span<std::byte> buffer, size_t& received)
    {
        const int result = ::recv(toSocket(socket), reinterpret_cast<char*>(buffer.data()), clampSize(buffer.size()), 0);

        if(result == SOCKET_ERROR)
            return getErrorStatus();

        if(result == 0)
            return SocketStatus::Disconnected;

        received = static_cast<size_t>(result);
        return SocketStatus::Done;
    }

    std::string getLastError()
    {
        return std::system_category().message(WSAGetLastError());
    }
} //namespace vlx::net::native
