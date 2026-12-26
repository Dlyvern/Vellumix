#include "tools/remote_server.hpp"

#include "tools/json_convert.hpp"
#include "tools/test_mode.hpp"
#include "tools/tool_registry.hpp"

#include "vellumix/core/log.hpp"
#include "vellumix/net/tcp_listener.hpp"
#include "vellumix/remote/line_socket.hpp"
#include "vellumix/remote/protocol.hpp"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <exception>
#include <format>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace vlx::editor::tools
{
    namespace
    {
        constexpr size_t k_maxClients = 8;
        constexpr size_t k_maxRequestSize = 1024 * 1024;

        struct PendingCall
        {
            nlohmann::json id;
            ToolResult result;
        };

        struct Client
        {
            remote::LineSocket socket;
            std::optional<PendingCall> pending;
            bool rejected{false};
        };

        nlohmann::json makeToolResponse(const ToolResult& result)
        {
            nlohmann::json content;

            if(result.getType() == ToolResult::Type::Png)
                content = {{"type", "image"}, {"mimeType", "image/png"}, {"data", result.getData()}};
            else
                content = {{"type", "text"}, {"text", result.getData()}};

            return
            {
                {"content", nlohmann::json::array({std::move(content)})},
                {"isError", result.getType() == ToolResult::Type::Error}
            };
        }

        void sendResult(Client& client, const nlohmann::json& id, nlohmann::json result)
        {
            client.socket.send(dump({{"id", id}, {"result", std::move(result)}}));
        }

        void sendError(Client& client, const nlohmann::json& id, const std::string& message)
        {
            client.socket.send(dump({{"id", id}, {"error", {{"message", message}}}}));
        }
    } //namespace

    struct RemoteServer::Impl
    {
        Impl(const ToolRegistry& tools, const TestMode& testMode) : tools(tools), testMode(testMode)
        {

        }

        void acceptClients();
        void updateClient(Client& client);
        void handleRequest(Client& client, const std::string& line);
        void updatePending(Client& client);

        const ToolRegistry& tools;
        const TestMode& testMode;
        std::unique_ptr<net::TcpListener> listener;
        std::vector<Client> clients;
    };

    std::unique_ptr<RemoteServer> RemoteServer::create(const ToolRegistry& tools, const TestMode& testMode, uint16_t port)
    {
        auto impl = std::make_unique<Impl>(tools, testMode);
        impl->listener = net::TcpListener::create(net::IpAddress::localhost(), port);

        if(!impl->listener)
            return nullptr;

        VLX_INFO("Remote control is listening on localhost:{}", impl->listener->getPort());

        return std::unique_ptr<RemoteServer>(new RemoteServer(std::move(impl)));
    }

    RemoteServer::RemoteServer(std::unique_ptr<Impl> impl) : m_impl(std::move(impl))
    {

    }

    RemoteServer::~RemoteServer() = default;

    void RemoteServer::poll()
    {
        m_impl->acceptClients();

        for(Client& client : m_impl->clients)
            m_impl->updateClient(client);

        std::erase_if(m_impl->clients, [](const Client& client)
        {
            return client.rejected || !client.socket.isConnected();
        });
    }

    bool RemoteServer::isBusy() const
    {
        return std::any_of(m_impl->clients.begin(), m_impl->clients.end(), [](const Client& client)
        {
            return client.pending || client.socket.hasUnsentData();
        });
    }

    void RemoteServer::Impl::acceptClients()
    {
        while(auto socket = listener->accept())
        {
            if(clients.size() >= k_maxClients)
            {
                VLX_WARN("Too many remote clients (max {})", k_maxClients);
                continue;
            }

            clients.push_back({remote::LineSocket(std::move(socket), k_maxRequestSize)});
        }
    }

    void RemoteServer::Impl::updateClient(Client& client)
    {
        client.socket.poll();
        updatePending(client);

        while(!client.rejected && !client.pending && !client.socket.hasUnsentData())
        {
            const std::optional<std::string> line = client.socket.receive();

            if(!line)
                return;

            handleRequest(client, *line);
        }
    }

    void RemoteServer::Impl::handleRequest(Client& client, const std::string& line)
    {
        const nlohmann::json request = nlohmann::json::parse(line, nullptr, false);

        if(!request.is_object())
        {
            VLX_WARN("Remote client did not send JSON, closing the connection");
            client.rejected = true;
            return;
        }

        const nlohmann::json id = request.value("id", nlohmann::json());

        try
        {
            const std::string method = request.at("method").get<std::string>();

            if(method == remote::k_listTools)
            {
                sendResult(client, id, {{"tools", tools.list()}});
                return;
            }

            if(method != remote::k_callTool)
            {
                sendError(client, id, std::format("Unknown method \"{}\"", method));
                return;
            }

            if(testMode.isActive())
            {
                sendResult(client, id, makeToolResponse(ToolResult::error("The editor is busy with a capture or measurement of another client, try again later")));
                return;
            }

            const nlohmann::json& parameters = request.at("params");
            const nlohmann::json arguments = parameters.value("arguments", nlohmann::json::object());

            client.pending = PendingCall{id, tools.call(parameters.at("name").get<std::string>(), arguments)};

            if(client.pending->result.getType() != ToolResult::Type::Deferred)
                updatePending(client);
        }
        catch(const std::exception& exception)
        {
            sendError(client, id, exception.what());
        }
    }

    void RemoteServer::Impl::updatePending(Client& client)
    {
        if(!client.pending)
            return;

        std::optional<ToolResult> result;

        try
        {
            result = client.pending->result.poll();
        }
        catch(const std::exception& exception)
        {
            result = ToolResult::error(exception.what());
        }

        if(!result)
            return;

        sendResult(client, client.pending->id, makeToolResponse(*result));
        client.pending.reset();
    }
} //namespace vlx::editor::tools
