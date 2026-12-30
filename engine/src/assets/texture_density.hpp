#ifndef VLX_ENGINE_ASSETS_TEXTURE_DENSITY_HPP
#define VLX_ENGINE_ASSETS_TEXTURE_DENSITY_HPP

#include "engine/assets/model_data.hpp"

namespace vlx::engine::assets
{
    class TextureDensity
    {
    public:
        static void measure(MeshData& mesh);

    private:
        struct Triangle
        {
            float density{0.0f};
            double surface{0.0};
        };

        static float measurePart(const MeshData& mesh, const MeshPart& part);
        static Triangle measureTriangle(const MeshVertex& a, const MeshVertex& b, const MeshVertex& c);
    };
} //namespace vlx::engine::assets

#endif //VLX_ENGINE_ASSETS_TEXTURE_DENSITY_HPP
