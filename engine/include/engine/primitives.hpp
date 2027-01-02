#ifndef VLX_ENGINE_PRIMITIVES_HPP
#define VLX_ENGINE_PRIMITIVES_HPP

#include "engine/assets/model_data.hpp"

#include <cstdint>
#include <string_view>

namespace vlx::engine
{
    enum class Primitive;
    struct Material;

    //Static class to create primitives
    class Primitives
    {
    public:
        static constexpr std::string_view k_material = "Default";

        static assets::MeshData make(Primitive primitive);
        static Material makeMaterial();
        static assets::MeshData cube(float size = 1);
        static assets::MeshData sphere(float radius = 1, uint32_t segments = 32, uint32_t rings = 16);
        static assets::MeshData plane(float size = 1);
    };
} //namespace vlx::engine

#endif //VLX_ENGINE_PRIMITIVES_HPP
