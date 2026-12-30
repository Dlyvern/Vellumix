#include "assets/texture_density.hpp"

#include "vellumix/math/math.hpp"

#include <algorithm>
#include <cmath>
#include <vector>

namespace vlx::engine::assets
{
    void TextureDensity::measure(MeshData& mesh)
    {
        for(MeshPart& part : mesh.parts)
            part.textureDensity = measurePart(mesh, part);
    }

    float TextureDensity::measurePart(const MeshData& mesh, const MeshPart& part)
    {
        constexpr double k_ignoredSurface = 0.01;

        std::vector<Triangle> triangles;
        triangles.reserve(part.indexCount / 3);
        double surface = 0.0;

        for(uint32_t i = part.indexOffset; i + 2 < part.indexOffset + part.indexCount; i += 3)
        {
            const Triangle triangle = measureTriangle(mesh.vertices[mesh.indices[i]], mesh.vertices[mesh.indices[i + 1]], mesh.vertices[mesh.indices[i + 2]]);

            if(triangle.surface <= 0.0)
                continue;

            surface += triangle.surface;
            triangles.push_back(triangle);
        }

        std::ranges::sort(triangles, {}, &Triangle::density);

        double passed = 0.0;

        for(const Triangle& triangle : triangles)
        {
            passed += triangle.surface;

            if(passed >= surface * k_ignoredSurface)
                return triangle.density;
        }

        return 0.0f;
    }

    TextureDensity::Triangle TextureDensity::measureTriangle(const MeshVertex& a, const MeshVertex& b, const MeshVertex& c)
    {
        constexpr double k_flat = 1e-12;
        constexpr double k_maxAnisotropy = 16.0;

        const math::Vec3 side = b.position - a.position;
        const math::Vec3 otherSide = c.position - a.position;
        const math::Vec2 uv = b.uv - a.uv;
        const math::Vec2 otherUv = c.uv - a.uv;

        const double sideSquared = math::dot(side, side);
        const double otherSquared = math::dot(otherSide, otherSide);
        const double both = math::dot(side, otherSide);
        const double surfaceSquared = sideSquared * otherSquared - both * both;

        if(!(surfaceSquared > sideSquared * otherSquared * k_flat))
            return {};

        const auto combine = [&](double first, double second, double otherFirst, double otherSecond)
        {
            return (first * second * otherSquared - (first * otherSecond + otherFirst * second) * both + otherFirst * otherSecond * sideSquared) / surfaceSquared;
        };

        const double uu = combine(uv.x, uv.x, otherUv.x, otherUv.x);
        const double vv = combine(uv.y, uv.y, otherUv.y, otherUv.y);
        const double mixed = combine(uv.x, uv.y, otherUv.x, otherUv.y);

        const double middle = (uu + vv) * 0.5;
        const double spread = std::sqrt((uu - vv) * (uu - vv) * 0.25 + mixed * mixed);
        const double largest = std::sqrt(std::max(middle + spread, 0.0));
        const double smallest = std::sqrt(std::max(middle - spread, 0.0));
        const double density = std::max(smallest, largest / k_maxAnisotropy);

        return {std::isfinite(density) ? static_cast<float>(density) : 0.0f, std::sqrt(surfaceSquared) * 0.5};
    }
} //namespace vlx::engine::assets
