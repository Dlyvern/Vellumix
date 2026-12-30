#include "engine/scene_file.hpp"

#include "scene_cells.hpp"
#include "scene_objects.hpp"

#include "engine/components/missing_mesh.hpp"
#include "engine/game_pack.hpp"
#include "engine/model_loader.hpp"

#include "vellumix/core/log.hpp"

#include <nlohmann/json.hpp>

#include <chrono>
#include <exception>
#include <unordered_set>
#include <vector>

namespace vlx::engine
{
    static void loadMissingMeshes(Scene& scene, ModelLoader& models)
    {
        std::vector<assets::AssetId> ids;
        std::unordered_set<assets::AssetId> known;

        scene.each<components::MissingMesh>([&](Entity, const components::MissingMesh& missing)
        {
            if(known.insert(missing.asset).second)
                ids.push_back(missing.asset);
        });

        models.loadInBackground(ids);
    }

    bool loadScene(const GamePack& pack, assets::AssetId id, Scene& scene, ModelLoader& models)
    {
        const auto start = std::chrono::steady_clock::now();
        const PrimitiveLoader loadPrimitive = [&](Primitive primitive) { return models.loadPrimitive(primitive); };

        try
        {
            const nlohmann::json json = nlohmann::json::parse(pack.readScene(id));
            const ArrangedScene arranged = SceneCells::arrange(json);

            Scene check("Check");
            addObjects(arranged, check, loadPrimitive);

            models.cancelLoading();
            scene.clear();
            addObjects(arranged, scene, loadPrimitive);
            loadMissingMeshes(scene, models);

            VLX_INFO("Loaded {} entities from {} in {:.1f} ms", scene.getEntityCount(), id.toString(), std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count());
            return true;
        }
        catch(const std::exception& error)
        {
            VLX_ERROR("Failed to read scene {}: {}", id.toString(), error.what());
            return false;
        }
    }
} //namespace vlx::engine
