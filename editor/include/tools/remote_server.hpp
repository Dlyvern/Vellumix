#ifndef VLX_EDITOR_TOOLS_REMOTE_SERVER_HPP
#define VLX_EDITOR_TOOLS_REMOTE_SERVER_HPP

#include <cstdint>
#include <memory>

namespace vlx::editor::tools
{
    class TestMode;
    class ToolRegistry;

    class RemoteServer
    {
    public:
        static std::unique_ptr<RemoteServer> create(const ToolRegistry& tools, const TestMode& testMode, uint16_t port);
        ~RemoteServer();
        RemoteServer(const RemoteServer&) = delete;
        RemoteServer& operator=(const RemoteServer&) = delete;

        void poll();
        bool isBusy() const;

    private:
        struct Impl;
        explicit RemoteServer(std::unique_ptr<Impl> impl);
        std::unique_ptr<Impl> m_impl;
    };
} //namespace vlx::editor::tools

#endif //VLX_EDITOR_TOOLS_REMOTE_SERVER_HPP
