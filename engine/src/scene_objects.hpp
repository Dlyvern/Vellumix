#ifndef VLX_ENGINE_SCENE_OBJECTS_HPP
#define VLX_ENGINE_SCENE_OBJECTS_HPP

#include "object_json.hpp"
#include "scene_cells.hpp"

#include "engine/scene.hpp"

#include <cstddef>
#include <vector>

namespace vlx::engine
{
    std::vector<Entity> addObjects(const ArrangedScene& arranged, Scene& scene, const PrimitiveLoader& loadPrimitive);
    size_t findSiblingIndex(Scene& scene, Entity parent, double order);
} //namespace vlx::engine

#endif //VLX_ENGINE_SCENE_OBJECTS_HPP
