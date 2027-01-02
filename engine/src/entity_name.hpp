#ifndef VLX_ENGINE_ENTITY_NAME_HPP
#define VLX_ENGINE_ENTITY_NAME_HPP

#include "engine/components/name.hpp"
#include "engine/scene.hpp"

#include <string>

namespace vlx::engine
{
    inline std::string getNameForLog(Entity entity)
    {
        const auto* name = entity.get<components::Name>();
        return name ? name->value : "An entity without a name";
    }
} //namespace vlx::engine

#endif //VLX_ENGINE_ENTITY_NAME_HPP
