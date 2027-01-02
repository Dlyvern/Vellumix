#ifndef VLX_ENGINE_HIDDEN_OBJECTS_HPP
#define VLX_ENGINE_HIDDEN_OBJECTS_HPP

#include "engine/cell_place.hpp"
#include "engine/scene.hpp"

#include <optional>

namespace vlx::engine
{
    namespace components
    {
        struct HiddenUntilComplete
        {
            CellPlace cell;
        };
    } //namespace components

    class HiddenObjects
    {
    public:
        static void hide(Entity entity, const CellPlace& cell);
        static void show(Scene& scene, const std::optional<CellPlace>& cell = std::nullopt);
        static bool isHidden(Entity entity);
    };
} //namespace vlx::engine

#endif //VLX_ENGINE_HIDDEN_OBJECTS_HPP
