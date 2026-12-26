#ifndef VLX_BRIDGE_EDITOR_LINK_HPP
#define VLX_BRIDGE_EDITOR_LINK_HPP

#include "vellumix/remote/line_socket.hpp"

#include <nlohmann/json_fwd.hpp>

#include <chrono>
#include <cstdint>
#include <functional>
#include <map>
#include <optional>
#include <string>
#include <string_view>

namespace vlx::bridge
{
    class EditorLink
    {
    public:
        using ReplyHandler = std::function<void(const nlohmann::json& result, const std::string& error)>;

        explicit EditorLink(uint16_t port);

        void setPort(uint16_t port);
        void disconnect();

        void poll();
        void call(std::string_view method, const nlohmann::json& parameters, ReplyHandler onReply);

        bool isConnected() const;
        bool isBusy() const;
        uint16_t getPort() const;

    private:
        using Clock = std::chrono::steady_clock;

        void connect();
        void handleReply(const std::string& line);

        uint16_t m_port{0};
        std::optional<remote::LineSocket> m_socket;
        Clock::time_point m_nextAttempt;

        uint64_t m_nextId{1};
        std::map<uint64_t, ReplyHandler> m_waiting;
    };
} //namespace vlx::bridge

#endif //VLX_BRIDGE_EDITOR_LINK_HPP
