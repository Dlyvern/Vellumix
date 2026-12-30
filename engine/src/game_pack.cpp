#include "engine/game_pack.hpp"

#include "pack/pack_file.hpp"
#include "pack/pack_names.hpp"
#include "pack/pack_program.hpp"

#include "vellumix/core/log.hpp"

#include <cstddef>
#include <cstring>
#include <optional>
#include <sstream>
#include <utility>
#include <vector>

namespace vlx::engine
{
    static std::string readText(const PackFile& file, std::string_view name)
    {
        const std::vector<std::byte> bytes = file.read(name);
        return {reinterpret_cast<const char*>(bytes.data()), bytes.size()};
    }

    std::unique_ptr<GamePack> GamePack::open(const std::filesystem::path& file)
    {
        std::optional<PackFile> opened = PackFile::open(file);

        if(!opened)
            return nullptr;

        std::unique_ptr<GamePack> pack(new GamePack(std::make_shared<const PackFile>(std::move(*opened))));
        return pack->m_startScene.isValid() ? std::move(pack) : nullptr;
    }

    GamePack::GamePack(std::shared_ptr<const PackFile> file) : m_file(std::move(file))
    {
        const std::vector<std::byte> start = m_file->read(pack::k_startScene);

        if(start.size() == sizeof(m_startScene.value))
            std::memcpy(&m_startScene.value, start.data(), start.size());

        for(const auto& [name, place] : m_file->getPlaces())
        {
            if(!name.starts_with(pack::k_modelFolder))
                continue;

            if(const std::optional<assets::AssetId> id = assets::AssetId::fromString(name.substr(pack::k_modelFolder.size())))
                m_database.add(*id, name);
        }
    }

    GamePack::~GamePack() = default;

    assets::AssetId GamePack::getStartScene() const
    {
        return m_startScene;
    }

    std::string GamePack::readScene(assets::AssetId scene) const
    {
        return readText(*m_file, pack::getSceneName(scene));
    }

    SettingsFile GamePack::readSettings() const
    {
        SettingsFile settings(SettingsLayer::Project, {}, {});
        settings.parse(readText(*m_file, pack::k_settings));
        return settings;
    }

    std::vector<std::string> GamePack::readLibraries() const
    {
        std::istringstream lines(readText(*m_file, pack::k_libraries));
        std::vector<std::string> libraries;

        for(std::string line; std::getline(lines, line);)
            libraries.push_back(line);

        return libraries;
    }

    std::vector<SceneProgram> GamePack::readPrograms() const
    {
        const std::vector<std::byte> bytes = m_file->read(pack::k_shaderVersion);
        uint64_t version{0};

        if(bytes.size() != sizeof(version))
            return {};

        std::memcpy(&version, bytes.data(), bytes.size());

        if(version != ScenePrograms::readShaderVersion())
        {
            VLX_WARN("The game data and the shaders of the game come from different versions of Vellumix, materials with a custom shader show their normal look");
            return {};
        }

        std::vector<SceneProgram> programs;

        for(const auto& [name, place] : m_file->getPlaces())
        {
            if(!name.starts_with(pack::k_shaderFolder))
                continue;

            if(std::optional<SceneProgram> program = readPackProgram(m_file->read(name)))
                programs.push_back(*std::move(program));
            else
                VLX_WARN("The custom shader {} in the game data is damaged, its materials show their normal look", name);
        }

        return programs;
    }

    const assets::AssetDatabase& GamePack::getDatabase() const
    {
        return m_database;
    }

    std::shared_ptr<const PackFile> GamePack::getFile() const
    {
        return m_file;
    }
} //namespace vlx::engine
