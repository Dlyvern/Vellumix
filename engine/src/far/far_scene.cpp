#include "far/far_scene.hpp"

#include "scene_cells.hpp"
#include "scene_objects.hpp"

#include "engine/components/missing_mesh.hpp"
#include "engine/components/own_materials.hpp"
#include "engine/components/physics.hpp"
#include "engine/components/scripts.hpp"
#include "engine/components/static_mesh.hpp"
#include "engine/scene.hpp"

#include <array>
#include <cstddef>
#include <optional>
#include <utility>

namespace vlx::engine
{
    FarScene::FarScene(const std::filesystem::path& scene) : m_folder(scene), m_main(m_folder.readMain()), m_world(SceneCells::arrange(m_main.json).world)
    {

    }

    const std::map<CellPlace, CellInfo>& FarScene::getCells() const
    {
        return m_main.cells;
    }

    const WorldSettings& FarScene::getWorldSettings() const
    {
        return m_world;
    }

    std::vector<FarObject> FarScene::readObjects(const CellPlace& place) const
    {
        constexpr size_t k_cellPart = 1;

        const std::vector<nlohmann::json> cells = m_folder.readCells(m_main, {&place, 1});
        const std::array<const nlohmann::json*, 2> parts{&m_main.json, &cells.front()};
        const ArrangedScene arranged = SceneCells::arrangeParts(parts);

        AssetStore primitives;

        const PrimitiveLoader addPrimitive = [&primitives](Primitive primitive)
        {
            Mesh mesh;
            mesh.primitive = primitive;
            return primitives.add(std::move(mesh));
        };

        Scene scene("Far");
        const std::vector<Entity> entities = addObjects(arranged, scene, addPrimitive);

        std::vector<FarObject> objects;
        std::vector<bool> isLeftOut(entities.size());

        for(size_t i = 0; i < entities.size(); ++i)
        {
            Entity entity = entities[i];
            const std::optional<size_t> parent = arranged.objects[i].parent;
            isLeftOut[i] = (parent && isLeftOut[*parent]) || canChange(entity);

            if(arranged.objects[i].part != k_cellPart || isLeftOut[i])
                continue;

            if(entity.get<components::MissingMesh>() || entity.get<components::StaticMesh>())
                objects.push_back(makeObject(entity, primitives));
        }

        return objects;
    }

    bool FarScene::canChange(Entity entity)
    {
        const auto* scripts = entity.get<components::Scripts>();
        return entity.get<components::RigidBody>() || (scripts && !scripts->names.empty());
    }

    FarObject FarScene::makeObject(Entity entity, const AssetStore& primitives)
    {
        FarObject object;
        object.matrix = entity.getWorldMatrix();

        if(const auto* missing = entity.get<components::MissingMesh>())
        {
            object.model = missing->asset;
            object.mesh = missing->mesh;
        }

        if(const auto* mesh = entity.get<components::StaticMesh>())
            object.primitive = primitives.get(mesh->mesh)->primitive;

        if(const auto* materials = entity.get<components::OwnMaterials>())
        {
            for(const auto& [name, file] : materials->getFiles())
                object.ownMaterials.emplace(name, file.asset);
        }

        return object;
    }
} //namespace vlx::engine
