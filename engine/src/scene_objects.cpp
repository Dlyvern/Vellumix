#include "scene_objects.hpp"

#include "engine/components/saved_object.hpp"

#include <limits>

namespace vlx::engine
{
    std::vector<Entity> addObjects(const ArrangedScene& arranged, Scene& scene, const PrimitiveLoader& loadPrimitive)
    {
        std::vector<Entity> entities;
        entities.reserve(arranged.objects.size());

        for(const ArrangedObject& object : arranged.objects)
        {
            Entity entity = scene.createEntity();

            if(object.parent)
                entity.setParent(entities.at(*object.parent));

            if(object.saved)
                entity.add<components::SavedObject>(*object.saved);

            readObject(*object.json, entity, loadPrimitive);
            entities.push_back(entity);
        }

        if(arranged.activeCamera)
            scene.setActiveCamera(entities.at(*arranged.activeCamera));

        scene.setWorldSettings(arranged.world);
        return entities;
    }

    size_t findSiblingIndex(Scene& scene, Entity parent, double order)
    {
        const auto getOrder = [&](size_t index)
        {
            Entity sibling = parent.isValid() ? parent.getChild(index) : scene.getRoot(index);
            const auto* saved = sibling.get<components::SavedObject>();
            return saved ? saved->order : std::numeric_limits<double>::infinity();
        };

        size_t first = 0;
        size_t count = parent.isValid() ? parent.getChildCount() : scene.getRootCount();

        while(count > 0)
        {
            const size_t half = count / 2;

            if(getOrder(first + half) > order)
            {
                count = half;
                continue;
            }

            first += half + 1;
            count -= half + 1;
        }

        return first;
    }
} //namespace vlx::engine
