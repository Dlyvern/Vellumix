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
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <system_error>

namespace
{
    constexpr std::chrono::milliseconds k_idleWait{100};
    constexpr std::chrono::milliseconds k_busyWait{5};

    struct Arguments
    {
        uint16_t port{vlx::remote::k_defaultPort};
        std::filesystem::path editorsFolder;
    };

    uint16_t parsePort(std::string_view text)
    {
        uint16_t port = 0;
        const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), port);

        return error == std::errc{} && end == text.data() + text.size() ? port : 0;
    }

    std::optional<Arguments> parseArguments(int argc, char** argv)
    {
        Arguments arguments;

        for(int i = 1; i < argc; i += 2)
        {
            const std::string_view name = argv[i];
            const char* value = i + 1 < argc ? argv[i + 1] : "";
            std::error_code error;

            if(name == "--port")
                arguments.port = parsePort(value);
            else if(name == "--editors")
                arguments.editorsFolder = std::filesystem::absolute(value, error);
            else
                return std::nullopt;

            if(std::string_view(value).empty() || arguments.port == 0 || error)
                return std::nullopt;
        }

        return arguments;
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
    const std::optional<Arguments> arguments = parseArguments(argc, argv);

    if(!arguments)
    {
        VLX_ERROR("Usage: vellumix_mcp [--port <number>] [--editors <folder>]");
        return 1;
    }

    vlx::bridge::EditorLink link(arguments->port);
    vlx::bridge::BridgeTools tools(link, arguments->editorsFolder);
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
