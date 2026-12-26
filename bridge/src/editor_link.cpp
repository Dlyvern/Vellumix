#include "editor_link.hpp"

#include "vellumix/core/log.hpp"
#include "vellumix/net/ip_address.hpp"

#include <nlohmann/json.hpp>

#include <format>
#include <utility>

namespace vlx::bridge
{
    namespace
    {
        constexpr size_t k_maxReplySize = 256 * 1024 * 1024;
        constexpr std::chrono::milliseconds k_connectTimeout{50};
        constexpr std::chrono::milliseconds k_retryInterval{1000};
    } //namespace

    EditorLink::EditorLink(uint16_t port) : m_port(port)
    {

    }

    void EditorLink::setPort(uint16_t port)
    {
        disconnect();
        m_port = port;
        m_nextAttempt = Clock::now();
    }

    void EditorLink::connect()
    {
        auto socket = net::TcpSocket::connect(net::IpAddress::localhost(), m_port, k_connectTimeout);
        m_nextAttempt = Clock::now() + k_retryInterval;

        if(!socket)
            return;

        VLX_INFO("Connected to the editor on port {}", m_port);
        m_socket.emplace(std::move(socket), k_maxReplySize);
    }

    void EditorLink::disconnect()
    {
        m_socket.reset();
        m_nextAttempt = Clock::now() + k_retryInterval;

        const std::map<uint64_t, ReplyHandler> waiting = std::exchange(m_waiting, {});

        for(const auto& [id, onReply] : waiting)
            onReply({}, "The connection to the editor was lost");
    }

    void EditorLink::poll()
    {
        if(!m_socket)
        {
            if(Clock::now() >= m_nextAttempt)
                connect();

            return;
        }

        m_socket->poll();

        while(m_socket)
        {
            const std::optional<std::string> line = m_socket->receive();

            if(!line)
                break;

            handleReply(*line);
        }

        if(m_socket && !m_socket->isConnected())
        {
            VLX_INFO("The editor closed the connection");
            disconnect();
        }
    }

    void EditorLink::call(std::string_view method, const nlohmann::json& parameters, ReplyHandler onReply)
    {
        if(!isConnected())
        {
            onReply({}, std::format("No editor answers on port {}. Start one with editor_launch, or see editor_connection", m_port));
            return;
        }

        const uint64_t id = m_nextId++;
        const nlohmann::json request = {{"id", id}, {"method", method}, {"params", parameters}};

        m_waiting.emplace(id, std::move(onReply));
        m_socket->send(request.dump(-1, ' ', false, nlohmann::json::error_handler_t::replace));
    }

    bool EditorLink::isConnected() const
    {
        return m_socket && m_socket->isConnected();
    }

    bool EditorLink::isBusy() const
    {
        return !m_waiting.empty();
    }

    uint16_t EditorLink::getPort() const
    {
        return m_port;
    }

    void EditorLink::handleReply(const std::string& line)
    {
        const nlohmann::json reply = nlohmann::json::parse(line, nullptr, false);

        if(!reply.is_object() || !reply.contains("id") || !reply["id"].is_number_unsigned())
        {
            VLX_WARN("The editor sent an invalid reply");
            return;
        }

        auto waiting = m_waiting.extract(reply["id"].get<uint64_t>());

        if(waiting.empty())
            return;

        const auto error = reply.find("error");

        if(error != reply.end())
        {
            const bool hasMessage = error->is_object() && error->contains("message") && (*error)["message"].is_string();
            waiting.mapped()({}, hasMessage ? (*error)["message"].get<std::string>() : "The editor reported an unknown error");
            return;
        }

        waiting.mapped()(reply.value("result", nlohmann::json::object()), {});
    }
} //namespace vlx::bridge
