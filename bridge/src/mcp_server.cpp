#include "mcp_server.hpp"

#include "bridge_tools.hpp"
#include "editor_link.hpp"

#include "vellumix/remote/protocol.hpp"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <array>
#include <exception>
#include <set>
#include <string_view>
#include <utility>
#include <vector>

namespace vlx::bridge
{
    namespace
    {
        constexpr int k_parseError = -32700;
        constexpr int k_invalidRequest = -32600;
        constexpr int k_methodNotFound = -32601;
        constexpr int k_invalidParams = -32602;

        constexpr std::array<std::string_view, 4> k_protocolVersions{"2025-11-25", "2025-06-18", "2025-03-26", "2024-11-05"};

        constexpr std::string_view k_instructions =
            "Controls the Vellumix editor, a Vulkan game engine editor. Use these tools instead of moving the user's mouse or taking desktop screenshots. "
            "At first the tools reach the editor that the user has open, if there is one. For tests start your own with editor_launch, also while the user has one open: "
            "it runs hidden beside it, and from then on every tool reaches your own editor until editor_stop. Positions are in metres, Y is up, angles are in degrees.";
    } //namespace

    struct McpServer::Impl
    {
        void send(const nlohmann::json& message);
        void reply(const nlohmann::json& id, const nlohmann::json& result);
        void fail(const nlohmann::json& id, int code, const std::string& message);

        void handleNotification(const std::string& method, const nlohmann::json& parameters);
        void handleRequest(const nlohmann::json& id, const std::string& method, const nlohmann::json& parameters);
        void initialize(const nlohmann::json& id, const nlohmann::json& parameters);
        void callTool(const nlohmann::json& id, const nlohmann::json& parameters);

        void fetchEditorTools();
        void replyToolLists();

        EditorLink& link;
        BridgeTools& tools;
        Writer write;

        std::set<nlohmann::json> active;
        std::vector<nlohmann::json> toolListRequests;

        nlohmann::json editorTools = nlohmann::json::array();
        bool initialized{false};
        bool wasConnected{false};
        bool fetchingTools{false};
    };

    McpServer::McpServer(EditorLink& link, BridgeTools& tools, Writer write) : m_impl(new Impl{link, tools, std::move(write)})
    {

    }

    McpServer::~McpServer() = default;

    void McpServer::handle(const std::string& line)
    {
        const nlohmann::json message = nlohmann::json::parse(line, nullptr, false);

        if(message.is_discarded())
        {
            m_impl->fail(nullptr, k_parseError, "Parse error");
            return;
        }

        const nlohmann::json id = message.is_object() ? message.value("id", nlohmann::json()) : nlohmann::json();
        const bool isReply = message.is_object() && (message.contains("result") || message.contains("error"));

        if(isReply)
            return;

        if(!message.is_object() || !message.contains("method") || !message["method"].is_string())
        {
            m_impl->fail(id, k_invalidRequest, "Invalid request");
            return;
        }

        const std::string method = message["method"].get<std::string>();
        const nlohmann::json parameters = message.value("params", nlohmann::json::object());

        if(!message.contains("id"))
        {
            m_impl->handleNotification(method, parameters);
            return;
        }

        try
        {
            m_impl->handleRequest(id, method, parameters);
        }
        catch(const std::exception& exception)
        {
            m_impl->fail(id, k_invalidParams, exception.what());
        }
    }

    void McpServer::poll()
    {
        const bool connected = m_impl->link.isConnected();

        if(connected && !m_impl->wasConnected)
            m_impl->fetchEditorTools();

        m_impl->wasConnected = connected;
        m_impl->replyToolLists();
    }

    bool McpServer::isBusy() const
    {
        return !m_impl->active.empty() || !m_impl->toolListRequests.empty();
    }

    void McpServer::Impl::send(const nlohmann::json& message)
    {
        write(message.dump(-1, ' ', false, nlohmann::json::error_handler_t::replace));
    }

    void McpServer::Impl::reply(const nlohmann::json& id, const nlohmann::json& result)
    {
        send({{"jsonrpc", "2.0"}, {"id", id}, {"result", result}});
    }

    void McpServer::Impl::fail(const nlohmann::json& id, int code, const std::string& message)
    {
        send({{"jsonrpc", "2.0"}, {"id", id}, {"error", {{"code", code}, {"message", message}}}});
    }

    void McpServer::Impl::handleNotification(const std::string& method, const nlohmann::json& parameters)
    {
        if(method == "notifications/initialized")
            initialized = true;

        if(method == "notifications/cancelled" && parameters.is_object())
            active.erase(parameters.value("requestId", nlohmann::json()));
    }

    void McpServer::Impl::handleRequest(const nlohmann::json& id, const std::string& method, const nlohmann::json& parameters)
    {
        if(method == "initialize")
            initialize(id, parameters);
        else if(method == "ping")
            reply(id, nlohmann::json::object());
        else if(method == "tools/list")
            toolListRequests.push_back(id);
        else if(method == "tools/call")
            callTool(id, parameters);
        else
            fail(id, k_methodNotFound, "Method not found: " + method);
    }

    void McpServer::Impl::initialize(const nlohmann::json& id, const nlohmann::json& parameters)
    {
        const std::string requested = parameters.value("protocolVersion", std::string());
        const bool supported = std::find(k_protocolVersions.begin(), k_protocolVersions.end(), requested) != k_protocolVersions.end();

        reply(id,
        {
            {"protocolVersion", supported ? std::string_view(requested) : k_protocolVersions.front()},
            {"capabilities", {{"tools", {{"listChanged", true}}}}},
            {"serverInfo", {{"name", "vellumix"}, {"version", "0.0.1"}}},
            {"instructions", k_instructions}
        });
    }

    void McpServer::Impl::callTool(const nlohmann::json& id, const nlohmann::json& parameters)
    {
        const std::string name = parameters.at("name").get<std::string>();
        const nlohmann::json arguments = parameters.value("arguments", nlohmann::json::object());

        active.insert(id);

        auto finish = [this, id](const nlohmann::json& result)
        {
            if(active.erase(id) > 0)
                reply(id, result);
        };

        if(tools.contains(name))
        {
            try
            {
                tools.call(name, arguments, finish);
            }
            catch(const std::exception& exception)
            {
                finish(makeTextResult(exception.what(), true));
            }

            return;
        }

        link.call(remote::k_callTool, {{"name", name}, {"arguments", arguments}}, [finish](const nlohmann::json& result, const std::string& error)
        {
            finish(error.empty() ? result : makeTextResult(error, true));
        });
    }

    void McpServer::Impl::fetchEditorTools()
    {
        fetchingTools = true;

        link.call(remote::k_listTools, nlohmann::json::object(), [this](const nlohmann::json& result, const std::string& error)
        {
            fetchingTools = false;

            if(!error.empty() || !result.contains("tools") || result["tools"] == editorTools)
                return;

            editorTools = result["tools"];

            if(initialized)
                send({{"jsonrpc", "2.0"}, {"method", "notifications/tools/list_changed"}});
        });
    }

    void McpServer::Impl::replyToolLists()
    {
        if(fetchingTools)
            return;

        for(const nlohmann::json& id : std::exchange(toolListRequests, {}))
        {
            nlohmann::json all = tools.list();
            all.insert(all.end(), editorTools.begin(), editorTools.end());
            reply(id, {{"tools", std::move(all)}});
        }
    }
} //namespace vlx::bridge
