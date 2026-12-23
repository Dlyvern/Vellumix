#include "engine/primitives.hpp"

#include <array>

namespace vlx::engine
{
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
} //namespace vlx::engine
