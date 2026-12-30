#include "scene_objects.hpp"

#include "engine/components/saved_object.hpp"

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

        return entities;
    }
} //namespace vlx::engine
