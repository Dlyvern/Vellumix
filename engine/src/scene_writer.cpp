#include "scene_writer.hpp"

#include "object_json.hpp"

#include "engine/components/light.hpp"
#include "engine/components/missing_mesh.hpp"
#include "engine/components/physics.hpp"
#include "engine/components/static_mesh.hpp"

#include <algorithm>
#include <functional>
#include <utility>

namespace vlx::engine
{
    size_t WrittenScene::countLostMeshes() const
    {
        size_t count = 0;

        for(size_t i = 0; i < objects.size(); ++i)
        {
            Entity entity = entities[i].entity;
            count += entity.get<components::StaticMesh>() && !objects[i].json.contains("staticMesh") && !objects[i].json.contains("terrain");
        }

        return count;
    }

    SceneWriter::SceneWriter(const AssetStore& assets, const assets::AssetDatabase& database) : m_assets(assets), m_database(database)
    {

    }

    WrittenScene SceneWriter::write(Scene& scene, double lastOrder) const
    {
        Progress progress;
        progress.activeCamera = scene.getActiveCamera();
        progress.lastOrder = lastOrder;
        progress.written.objects.reserve(scene.getEntityCount());
        progress.written.entities.reserve(scene.getEntityCount());

        std::vector<Entity> roots;
        scene.eachRoot([&](Entity entity) { roots.push_back(entity); });
        addSiblings(progress, roots, std::nullopt, math::identity());
        return std::move(progress.written);
    }

    size_t SceneWriter::findHash(Entity entity) const
    {
        const auto* saved = entity.get<components::SavedObject>();
        Entity parent = entity.getParent();
        const auto* savedParent = parent.get<components::SavedObject>();
        return makeHash(writeObject(entity, m_assets, m_database), saved ? *saved : components::SavedObject{}, savedParent ? savedParent->id : assets::AssetId{});
    }

    void SceneWriter::addSiblings(Progress& progress, const std::vector<Entity>& siblings, std::optional<size_t> parent, const math::Mat4& parentMatrix) const
    {
        std::vector<std::optional<double>> orders;

        for(Entity entity : siblings)
        {
            const auto* saved = entity.get<components::SavedObject>();
            orders.push_back(saved ? std::optional(saved->order) : std::nullopt);
        }

        const std::vector<double> newOrders = SceneCells::findOrders(orders, progress.lastOrder);
        const assets::AssetId parentId = parent ? progress.written.objects[*parent].saved.id : assets::AssetId{};

        for(size_t i = 0; i < siblings.size(); ++i)
        {
            const Entity entity = siblings[i];
            const math::Mat4 matrix = parentMatrix * entity.getTransform().matrix();
            const size_t index = progress.written.objects.size();

            SceneObject object;
            object.json = writeObject(entity, m_assets, m_database);
            object.parent = parent;
            object.saved = number(progress, entity, newOrders[i]);
            measure(entity, matrix, object);

            progress.written.entities.push_back({entity, matrix, makeHash(object.json, object.saved, parentId)});
            progress.written.objects.push_back(std::move(object));

            if(entity == progress.activeCamera)
                progress.written.activeCamera = index;

            std::vector<Entity> children;
            entity.eachChild([&](Entity child) { children.push_back(child); });
            addSiblings(progress, children, index, matrix);
        }
    }

    components::SavedObject SceneWriter::number(Progress& progress, Entity entity, double order)
    {
        auto* existing = entity.get<components::SavedObject>();
        components::SavedObject saved{existing ? existing->id : assets::AssetId::generate(), order};

        while(!progress.ids.insert(saved.id).second)
            saved.id = assets::AssetId::generate();

        if(!existing)
        {
            entity.add<components::SavedObject>(saved);
            return saved;
        }

        existing->id = saved.id;
        existing->order = saved.order;
        return saved;
    }

    size_t SceneWriter::makeHash(const nlohmann::json& json, const components::SavedObject& saved, assets::AssetId parent)
    {
        const std::hash<nlohmann::json> hash;
        return hash(nlohmann::json::array({hash(json), saved.order, parent.value}));
    }

    void SceneWriter::measure(Entity entity, const math::Mat4& matrix, SceneObject& object) const
    {
        object.position = math::Vec3(matrix[3]);
        object.bounds = {object.position, object.position};

        const auto addAround = [&](const math::Vec3& center, const math::Vec3& half)
        {
            object.bounds = math::merge(object.bounds, math::transform({center - half, center + half}, matrix));
        };

        const auto addLight = [&](float range)
        {
            object.bounds = math::merge(object.bounds, {object.position - math::Vec3(range), object.position + math::Vec3(range)});
        };

        if(const auto* missing = entity.get<components::MissingMesh>())
        {
            object.model = missing->asset;
            object.knowsBounds = false;
            object.shape = object.bounds;
        }

        if(const auto* staticMesh = entity.get<components::StaticMesh>())
        {
            if(const Mesh* mesh = m_assets.get(staticMesh->mesh))
            {
                object.shape = math::transform(mesh->bounds, matrix);
                object.bounds = math::merge(object.bounds, *object.shape);

                if(mesh->source.isValid())
                    object.model = mesh->source;
            }
        }

        if(const auto* light = entity.get<components::PointLight>())
            addLight(light->range);

        if(const auto* light = entity.get<components::SpotLight>())
            addLight(light->range);

        if(const auto* box = entity.get<components::BoxCollider>())
            addAround(box->center, box->size * 0.5f);

        if(const auto* sphere = entity.get<components::SphereCollider>())
            addAround(sphere->center, math::Vec3(sphere->radius));

        if(const auto* capsule = entity.get<components::CapsuleCollider>())
            addAround(capsule->center, {capsule->radius, std::max(capsule->height * 0.5f, capsule->radius), capsule->radius});

        if(const auto* character = entity.get<components::Character>())
            addAround(character->center, {character->radius, std::max(character->height * 0.5f, character->radius), character->radius});
    }
} //namespace vlx::engine
