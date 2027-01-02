#include "engine/script/script_materials.hpp"

#include "engine/assets/asset_database.hpp"
#include "engine/assets/material_file.hpp"
#include "engine/script/script_registry.hpp"

#include "vellumix/core/log.hpp"

#include <filesystem>
#include <optional>
#include <utility>

namespace vlx::engine::script
{
    ScriptMaterials::ScriptMaterials(Files files) : m_files(std::move(files))
    {

    }

    ScriptMaterials ScriptMaterials::find(const ScriptRegistry& registry, const assets::AssetDatabase& database)
    {
        Files files;

        for(const auto& [name, file] : registry.getMaterials())
        {
            const std::optional<std::filesystem::path> path = database.findPath(assets::AssetReference{{}, file});
            const bool isMaterial = path && path->extension() == assets::k_materialExtension;

            if(!isMaterial)
                VLX_ERROR("The scripts use the material \"{}\", but {} is no material in the assets folder of the project", name, file);

            files.emplace(name, isMaterial ? database.findId(*path).value_or(assets::AssetId{}) : assets::AssetId{});
        }

        return ScriptMaterials(std::move(files));
    }

    assets::AssetReference ScriptMaterials::get(std::string_view name)
    {
        const auto [entry, isUnknown] = m_files.try_emplace(std::string(name));

        if(isUnknown)
            VLX_ERROR("The scripts know no material \"{}\". Add it in registerGame with game.scripts.addMaterial", name);

        return {entry->second, {}};
    }

    const ScriptMaterials::Files& ScriptMaterials::getFiles() const
    {
        return m_files;
    }

    std::vector<assets::AssetId> ScriptMaterials::getIds() const
    {
        std::vector<assets::AssetId> ids;

        for(const auto& [name, id] : m_files)
        {
            if(id.isValid())
                ids.push_back(id);
        }

        return ids;
    }
} //namespace vlx::engine::script
