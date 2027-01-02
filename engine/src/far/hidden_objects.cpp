#include "far/hidden_objects.hpp"

#include <vector>

namespace vlx::engine
{
    void HiddenObjects::hide(Entity entity, const CellPlace& cell)
    {
        entity.add<components::HiddenUntilComplete>({cell});
    }

    void HiddenObjects::show(Scene& scene, const std::optional<CellPlace>& cell)
    {
        std::vector<Entity> shown;

        scene.each<components::HiddenUntilComplete>([&](Entity entity, const components::HiddenUntilComplete& hidden)
        {
            if(!cell || hidden.cell == *cell)
                shown.push_back(entity);
        });

        for(Entity entity : shown)
            entity.remove<components::HiddenUntilComplete>();
    }

    bool HiddenObjects::isHidden(Entity entity)
    {
        return entity.get<components::HiddenUntilComplete>() != nullptr;
    }
} //namespace vlx::engine
