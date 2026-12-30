#include "game_build.hpp"

#include "engine/assets/file_name.hpp"

#include "vellumix/core/log.hpp"
#include "vellumix/core/path.hpp"

#include <format>
#include <fstream>
#include <system_error>
#include <utility>
#include <vector>

namespace vlx::editor
{
    static bool canReplace(const std::filesystem::path& file)
    {
        std::error_code error;
        return !std::filesystem::exists(file, error) || std::ofstream(file, std::ios::in | std::ios::out | std::ios::binary).is_open();
    }

    static std::string describeBlocked(const std::filesystem::path& program)
    {
        return std::format("{} could not be written. Close the game if it is still running.", core::toUtf8(program.filename()));
    }

    GameBuild prepareGame(const GameProgram& game, std::string_view name, const std::filesystem::path& folder)
    {
        const std::string fileName = engine::assets::toFileName(name);
        GameBuild build;
        std::error_code error;

        if(fileName.empty())
        {
            build.error = "The project needs a name first.";
            return build;
        }

        if(!std::filesystem::is_regular_file(game.file, error))
        {
            VLX_ERROR("The game program {} is missing", core::toUtf8(game.file));
            build.error = std::format("{} is missing beside the editor.", core::toUtf8(game.file.filename()));
            return build;
        }

        std::filesystem::create_directories(folder, error);

        if(error)
        {
            VLX_ERROR("Failed to create {}: {}", core::toUtf8(folder), error.message());
            build.error = "The folder could not be created. The log says why.";
            return build;
        }

        std::filesystem::path program = folder / core::fromUtf8(fileName);
        program += game.file.extension();

        if(canReplace(program))
            build.program = program;
        else
            build.error = describeBlocked(program);

        return build;
    }

    GameBuild buildGame(const GameProgram& game, std::string_view name, const std::filesystem::path& folder, std::span<const platform::IconPicture> icon)
    {
        using std::filesystem::copy_options;

        GameBuild build = prepareGame(game, name, folder);

        if(!build.error.empty())
            return build;

        const std::filesystem::path program = std::exchange(build.program, {});
        const std::filesystem::path source = game.file.parent_path();
        std::error_code error;
        std::filesystem::copy_file(game.file, program, copy_options::overwrite_existing, error);

        if(error)
        {
            VLX_ERROR("Failed to write {}: {}", core::toUtf8(program), error.message());
            build.error = describeBlocked(program);
            return build;
        }

        std::vector<std::filesystem::path> libraries = game.scripts;

        for(const std::string& library : game.libraries)
            libraries.push_back(source / library);

        for(const std::filesystem::path& library : libraries)
        {
            std::filesystem::copy_file(library, folder / library.filename(), copy_options::overwrite_existing, error);

            if(error)
            {
                VLX_ERROR("Failed to copy {} to {}: {}", core::toUtf8(library), core::toUtf8(folder), error.message());
                build.error = std::format("{} could not be copied. The log says why.", core::toUtf8(library.filename()));
                return build;
            }
        }

        constexpr std::string_view k_besideProgram = "game_files";

        for(const std::string_view part : {std::string_view("shaders"), std::string_view("fonts"), k_besideProgram})
        {
            const std::filesystem::path target = part == k_besideProgram ? folder : folder / part;
            std::filesystem::copy(source / part, target, copy_options::overwrite_existing | copy_options::recursive, error);

            if(error)
            {
                VLX_ERROR("Failed to copy {} to {}: {}", part, core::toUtf8(folder), error.message());
                build.error = std::format("The folder \"{}\" could not be copied. The log says why.", part);
                return build;
            }
        }

        if(!icon.empty() && !platform::setProgramIcon(program, icon))
            build.warning = "The game has no icon, it could not be written. The log says why.";

        build.program = program;
        return build;
    }
} //namespace vlx::editor
