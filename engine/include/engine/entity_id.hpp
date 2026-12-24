#ifndef VLX_ENGINE_ENTITY_ID_HPP
#define VLX_ENGINE_ENTITY_ID_HPP

#include "vellumix/core/handle.hpp"

namespace vlx::engine
{
    using EntityId = core::Handle<struct EntityTag>;
} //namespace vlx::engine

#endif //VLX_ENGINE_ENTITY_ID_HPP