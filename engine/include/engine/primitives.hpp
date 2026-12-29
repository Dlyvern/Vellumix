#ifndef VLX_ENGINE_PRIMITIVES_HPP
#define VLX_ENGINE_PRIMITIVES_HPP

#include "engine/assets/model_data.hpp"

#include <cstdint>

namespace vlx::engine
{
    //Static class to create primitives
    class Primitives
    {
    public:
        static assets::MeshData cube(float size = 1);
        static assets::MeshData sphere(float radius = 1, uint32_t segments = 32, uint32_t rings = 16);
    };
} //namespace vlx::engine

#endif //VLX_ENGINE_PRIMITIVES_HPP
