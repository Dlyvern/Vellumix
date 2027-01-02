#ifndef VLX_ENGINE_FAR_SCENE_HPP
#define VLX_ENGINE_FAR_SCENE_HPP

#include "far/far_object.hpp"
#include "scene_folder.hpp"

#include "engine/asset_store.hpp"
#include "engine/cell_info.hpp"
#include "engine/cell_place.hpp"
#include "engine/entity.hpp"
#include "engine/world_settings.hpp"

#include <filesystem>
#include <map>
#include <vector>

namespace vlx::engine
{
    class FarScene
    {
    public:
        explicit FarScene(const std::filesystem::path& scene);

        const std::map<CellPlace, CellInfo>& getCells() const;
        const WorldSettings& getWorldSettings() const;
        std::vector<FarObject> readObjects(const CellPlace& place) const;

    private:
        static bool canChange(Entity entity);
        static FarObject makeObject(Entity entity, const AssetStore& primitives);

        SceneFolder m_folder;
        SceneFolder::Main m_main;
        WorldSettings m_world;
    };
} //namespace vlx::engine

#endif //VLX_ENGINE_FAR_SCENE_HPP
