#ifndef VLX_ENGINE_SCENE_WRITER_HPP
#define VLX_ENGINE_SCENE_WRITER_HPP

#include "scene_cells.hpp"

#include "engine/asset_store.hpp"
#include "engine/assets/asset_database.hpp"
#include "engine/assets/asset_id.hpp"
#include "engine/components/saved_object.hpp"
#include "engine/scene.hpp"

#include "vellumix/math/math.hpp"

#include <nlohmann/json.hpp>

#include <cstddef>
#include <optional>
#include <unordered_set>
#include <vector>

namespace vlx::engine
{
    struct WrittenEntity
    {
        Entity entity;
        math::Mat4 matrix{1.0f};
        size_t hash{0};
    };

    struct WrittenScene
    {
        std::vector<SceneObject> objects;
        std::vector<WrittenEntity> entities;
        std::optional<size_t> activeCamera;

        size_t countLostMeshes() const;
    };

    class SceneWriter
    {
    public:
        SceneWriter(const AssetStore& assets, const assets::AssetDatabase& database);

        WrittenScene write(Scene& scene, double lastOrder) const;
        size_t findHash(Entity entity) const;

    private:
        struct Progress
        {
            WrittenScene written;
            Entity activeCamera;
            std::unordered_set<assets::AssetId> ids;
            double lastOrder{0.0};
        };

        void addSiblings(Progress& progress, const std::vector<Entity>& siblings, std::optional<size_t> parent, const math::Mat4& parentMatrix) const;
        void measure(Entity entity, const math::Mat4& matrix, SceneObject& object) const;

        static components::SavedObject number(Progress& progress, Entity entity, double order);
        static size_t makeHash(const nlohmann::json& json, const components::SavedObject& saved, assets::AssetId parent);

        const AssetStore& m_assets;
        const assets::AssetDatabase& m_database;
    };
} //namespace vlx::engine

#endif //VLX_ENGINE_SCENE_WRITER_HPP
