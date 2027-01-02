#include "engine/script/script.hpp"

#include "entity_name.hpp"

#include "vellumix/core/log.hpp"

#include <utility>

namespace vlx::engine::script
{
    GameBody Script::body()
    {
        const GameBody body = m_physics->findBody(m_entity);

        if(!body.isValid() && !std::exchange(m_hasWarnedAboutBody, true))
            VLX_WARN("{} needs a Rigid Body and a collider, without them its script can not push it", getNameForLog(m_entity));

        return body;
    }

    GameCharacter Script::character()
    {
        const GameCharacter character = m_physics->findCharacter(m_entity);

        if(!character.isValid() && !std::exchange(m_hasWarnedAboutCharacter, true))
            VLX_WARN("{} needs a Character, without it its script can not let it walk", getNameForLog(m_entity));

        return character;
    }
} //namespace vlx::engine::script
