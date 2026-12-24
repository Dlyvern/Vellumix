#ifndef VLX_BRIDGE_MCP_SERVER_HPP
#define VLX_BRIDGE_MCP_SERVER_HPP

#include <nlohmann/json_fwd.hpp>

#include <functional>
#include <memory>
#include <string>

namespace vlx::bridge
{
    class BridgeTools;
    class EditorLink;

    class McpServer
    {
    public:
        using Writer = std::function<void(const std::string& line)>;

        McpServer(EditorLink& link, BridgeTools& tools, Writer write);
        ~McpServer();
        McpServer(const McpServer&) = delete;
        McpServer& operator=(const McpServer&) = delete;

        void handle(const std::string& line);
        void poll();

        bool isBusy() const;

    private:
        struct Impl;
        std::unique_ptr<Impl> m_impl;
    };
} //namespace vlx::bridge

#endif //VLX_BRIDGE_MCP_SERVER_HPP
