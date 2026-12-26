#include "bridge_tools.hpp"
#include "editor_link.hpp"
#include "mcp_server.hpp"
#include "stdin_reader.hpp"

#include "vellumix/core/log.hpp"
#include "vellumix/remote/protocol.hpp"

#include <charconv>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <optional>
#include <string>
#include <string_view>

namespace
{
    constexpr std::chrono::milliseconds k_idleWait{100};
    constexpr std::chrono::milliseconds k_busyWait{5};

    std::optional<uint16_t> parsePort(int argc, char** argv)
    {
        if(argc == 1)
            return vlx::remote::k_defaultPort;

        if(argc != 3 || std::string_view(argv[1]) != "--port")
            return std::nullopt;

        const std::string_view text = argv[2];
        uint16_t port = 0;
        const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), port);

        if(error != std::errc{} || end != text.data() + text.size() || port == 0)
            return std::nullopt;

        return port;
    }

    void writeLine(const std::string& line)
    {
        std::fwrite(line.data(), 1, line.size(), stdout);
        std::fputc('\n', stdout);
        std::fflush(stdout);
    }
} //namespace

int main(int argc, char** argv)
{
    const std::optional<uint16_t> port = parsePort(argc, argv);

    if(!port)
    {
        VLX_ERROR("Usage: vellumix_mcp [--port <number>]");
        return 1;
    }

    vlx::bridge::EditorLink link(*port);
    vlx::bridge::BridgeTools tools(link);
    vlx::bridge::McpServer server(link, tools, writeLine);
    vlx::bridge::StdinReader input;

    while(!input.isClosed())
    {
        const bool busy = server.isBusy() || tools.isBusy() || link.isBusy();

        if(const std::optional<std::string> line = input.receive(busy ? k_busyWait : k_idleWait))
            server.handle(*line);

        link.poll();
        tools.poll();
        server.poll();
    }

    tools.closeHiddenEditor();
}
