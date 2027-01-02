#ifndef VLX_ENGINE_SCRIPT_SCRIPT_MATERIALS_HPP
#define VLX_ENGINE_SCRIPT_SCRIPT_MATERIALS_HPP

#include "engine/assets/asset_id.hpp"
#include "engine/assets/asset_reference.hpp"

#include <functional>
#include <map>
#include <string>
#include <string_view>
#include <vector>

namespace vlx::engine::assets
{
    class AssetDatabase;
} //namespace vlx::engine::assets

namespace vlx::engine::script
{
    class ScriptRegistry;

    class ScriptMaterials
    {
    public:
        using Files = std::map<std::string, assets::AssetId, std::less<>>;

        ScriptMaterials() = default;
        explicit ScriptMaterials(Files files);

        static ScriptMaterials find(const ScriptRegistry& registry, const assets::AssetDatabase& database);

        assets::AssetReference get(std::string_view name);
        const Files& getFiles() const;
        std::vector<assets::AssetId> getIds() const;

    private:
        Files m_files;
    };
} //namespace vlx::engine::script

#endif //VLX_ENGINE_SCRIPT_SCRIPT_MATERIALS_HPP
