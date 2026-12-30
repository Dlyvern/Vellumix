#include "game.hpp"

#include "vellumix/core/path.hpp"
#include "vellumix/platform/diagnostics.hpp"
#include "vellumix/platform/process.hpp"
#include "vellumix/platform/user_directory.hpp"

#include <filesystem>

int main()
{
    const std::filesystem::path name = vlx::platform::getExecutablePath().stem();
    const std::filesystem::path logDirectory = vlx::platform::getUserLogDirectory();

    const auto diagnostics = vlx::platform::Diagnostics::start({
        .program = vlx::core::toUtf8(name),
        .version = VLX_GAME_ENGINE_VERSION,
        .directory = logDirectory.empty() ? logDirectory : logDirectory / "Vellumix" / "Games" / name / "Logs"
    });

    vlx::game::Game game(vlx::core::toUtf8(name));

    if(!game.start(vlx::platform::getExecutableDirectory()))
        return 1;

    game.run();
}
