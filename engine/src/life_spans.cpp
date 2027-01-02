#include "life_spans.hpp"

#include "engine/components/life_span.hpp"

#include <vector>

namespace vlx::engine
{
    void advanceLifeSpans(Scene& scene, float seconds)
    {
        std::vector<Entity> over;

        scene.each<components::LifeSpan>([&](Entity entity, components::LifeSpan& life)
        {
            life.age += seconds;

            if(life.isOver())
                over.push_back(entity);
        });

        scene.destroy(over);
    }
} //namespace vlx::engine
