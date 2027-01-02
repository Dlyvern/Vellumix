#ifndef VLX_ENGINE_GAME_PACK_HPP
#define VLX_ENGINE_GAME_PACK_HPP

#include "engine/assets/asset_database.hpp"
#include "engine/assets/asset_id.hpp"
#include "engine/far_world.hpp"
#include "engine/played_world.hpp"
#include "engine/scene_programs.hpp"
#include "engine/script/script_materials.hpp"
#include "engine/settings/settings_file.hpp"

#include <filesystem>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace vlx::engine
{
    class PackFile;

    class GamePack
    {
    public:
        static constexpr std::string_view k_extension = ".vlxpack";

        static std::unique_ptr<GamePack> open(const std::filesystem::path& file);
        ~GamePack();
        GamePack(const GamePack&) = delete;
        GamePack& operator=(const GamePack&) = delete;

        assets::AssetId getStartScene() const;
        std::string readScene(assets::AssetId scene) const;
        std::vector<PlayedCell> findCells(assets::AssetId scene) const;
        std::vector<FarCell> findFarCells(assets::AssetId scene) const;
        SettingsFile readSettings() const;
        std::vector<std::string> readLibraries() const;
        script::ScriptMaterials readScriptMaterials() const;
        std::vector<SceneProgram> readPrograms() const;

        const assets::AssetDatabase& getDatabase() const;
        std::shared_ptr<const PackFile> getFile() const;

    private:
        explicit GamePack(std::shared_ptr<const PackFile> file);

        std::shared_ptr<const PackFile> m_file;
        assets::AssetDatabase m_database;
        assets::AssetId m_startScene;
    };
} //namespace vlx::engine

#endif //VLX_ENGINE_GAME_PACK_HPP
