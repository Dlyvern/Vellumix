#include "engine/primitives.hpp"

#include "engine/asset_store.hpp"

#include <array>
#include <cmath>

namespace vlx::engine
{
    assets::MeshData Primitives::make(Primitive primitive)
    {
        constexpr float k_sphereRadius = 0.5f;

        switch(primitive)
        {
            case Primitive::Cube: return cube();
            case Primitive::Sphere: return sphere(k_sphereRadius);
            case Primitive::None: break;
        }

        return {};
    }

    Material Primitives::makeMaterial()
    {
        Material material;
        material.name = k_material;
        material.baseColorFactor = math::Vec4(0.8f, 0.8f, 0.8f, 1.0f);
        return material;
    }

    assets::MeshData Primitives::cube(float size)
    {
        struct Face
        {
            math::Vec3 normal;
            math::Vec3 right;
            math::Vec3 up;
        };

        const std::array<Face, 6> faces{{
            {{ 0.0f,  0.0f,  1.0f}, { 1.0f, 0.0f,  0.0f}, {0.0f, 1.0f,  0.0f}},
            {{ 0.0f,  0.0f, -1.0f}, {-1.0f, 0.0f,  0.0f}, {0.0f, 1.0f,  0.0f}},
            {{-1.0f,  0.0f,  0.0f}, { 0.0f, 0.0f,  1.0f}, {0.0f, 1.0f,  0.0f}},
            {{ 1.0f,  0.0f,  0.0f}, { 0.0f, 0.0f, -1.0f}, {0.0f, 1.0f,  0.0f}},
            {{ 0.0f,  1.0f,  0.0f}, { 1.0f, 0.0f,  0.0f}, {0.0f, 0.0f, -1.0f}},
            {{ 0.0f, -1.0f,  0.0f}, { 1.0f, 0.0f,  0.0f}, {0.0f, 0.0f,  1.0f}},
        }};

        const std::array<math::Vec2, 4> corners{{{-1.0f, -1.0f}, {1.0f, -1.0f}, {1.0f, 1.0f}, {-1.0f, 1.0f}}};
        const std::array<math::Vec2, 4> uvs{{{0.0f, 1.0f}, {1.0f, 1.0f}, {1.0f, 0.0f}, {0.0f, 0.0f}}};

        const float half = size * 0.5f;

        assets::MeshData mesh;
        mesh.name = "Cube";
        mesh.vertices.reserve(faces.size() * 4);
        mesh.indices.reserve(faces.size() * 6);

        for(const Face& face : faces)
        {
            const uint32_t base = static_cast<uint32_t>(mesh.vertices.size());

            for(size_t i = 0; i < corners.size(); ++i)
            {
                assets::MeshVertex& vertex = mesh.vertices.emplace_back();
                vertex.position = (face.normal + face.right * corners[i].x + face.up * corners[i].y) * half;
                vertex.normal = face.normal;
                vertex.uv = uvs[i];
            }

            for(const uint32_t index : {0u, 1u, 2u, 2u, 3u, 0u})
            {
                mesh.indices.push_back(base + index);
            }
        }

        assets::MeshPart& part = mesh.parts.emplace_back();
        part.indexCount = static_cast<uint32_t>(mesh.indices.size());
        part.materialIndex = 0;

        return mesh;
    }

    assets::MeshData Primitives::sphere(float radius, uint32_t segments, uint32_t rings)
    {
        assets::MeshData mesh;
        mesh.name = "Sphere";
        mesh.vertices.reserve((rings + 1) * (segments + 1));
        mesh.indices.reserve((rings - 1) * segments * 6);

        for(uint32_t ring = 0; ring <= rings; ++ring)
        {
            const float v = static_cast<float>(ring) / rings;
            const float polar = v * math::k_pi;

            for(uint32_t segment = 0; segment <= segments; ++segment)
            {
                const float u = static_cast<float>(segment) / segments;
                const float around = u * 2.0f * math::k_pi;

                assets::MeshVertex& vertex = mesh.vertices.emplace_back();
                vertex.normal = {std::sin(polar) * std::sin(around), std::cos(polar), std::sin(polar) * std::cos(around)};
                vertex.position = vertex.normal * radius;
                vertex.uv = {u, v};
            }
        }

        for(uint32_t ring = 0; ring < rings; ++ring)
        {
            for(uint32_t segment = 0; segment < segments; ++segment)
            {
                const uint32_t topLeft = ring * (segments + 1) + segment;
                const uint32_t topRight = topLeft + 1;
                const uint32_t bottomLeft = topLeft + segments + 1;
                const uint32_t bottomRight = bottomLeft + 1;

                if(ring + 1 < rings)
                    mesh.indices.insert(mesh.indices.end(), {bottomLeft, bottomRight, topRight});

                if(ring > 0)
                    mesh.indices.insert(mesh.indices.end(), {topRight, topLeft, bottomLeft});
            }
        }

        assets::MeshPart& part = mesh.parts.emplace_back();
        part.indexCount = static_cast<uint32_t>(mesh.indices.size());
        part.materialIndex = 0;

        return mesh;
    }

    assets::MeshData Primitives::plane(float size)
    {
        const float half = size * 0.5f;

        assets::MeshData mesh;
        mesh.name = "Plane";
        mesh.indices = {0, 1, 2, 2, 3, 0};

        for(const math::Vec2 corner : {math::Vec2(-half, half), math::Vec2(half, half), math::Vec2(half, -half), math::Vec2(-half, -half)})
        {
            assets::MeshVertex& vertex = mesh.vertices.emplace_back();
            vertex.position = {corner.x, 0.0f, corner.y};
            vertex.normal = {0.0f, 1.0f, 0.0f};
            vertex.uv = corner;
        }

        assets::MeshPart& part = mesh.parts.emplace_back();
        part.indexCount = static_cast<uint32_t>(mesh.indices.size());
        part.materialIndex = 0;

        return mesh;
    }
} //namespace vlx::engine
