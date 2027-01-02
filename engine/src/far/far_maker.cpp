#include "far/far_maker.hpp"

#include "far/far_simplifier.hpp"

#include "assets/mesh_optimizer.hpp"
#include "assets/mesh_packer.hpp"
#include "assets/shared_corners.hpp"
#include "assets/texture_density.hpp"

#include <cmath>
#include <cstddef>
#include <map>
#include <string>
#include <tuple>
#include <unordered_map>
#include <utility>

namespace vlx::engine
{
    FarMaker::FarMaker(const FarMeshes& meshes) : m_meshes(meshes)
    {

    }

    math::Vec3 FarMaker::getOrigin(const CellPlace& place)
    {
        const math::Vec2 corner = place.getCorner();
        return {corner.x, 0.0f, corner.y};
    }

    std::optional<FarVersion> FarMaker::make(const CellPlace& place, std::span<const FarObject> objects, std::span<const FarObject> neighbours, const std::atomic<bool>& cancelled) const
    {
        FarVersion version;
        const math::Vec3 origin = getOrigin(place);
        const assets::MeshData joined = join(origin, objects, version.materials);

        if(joined.indices.empty())
            return FarVersion{};

        math::AABB area{joined.vertices.front().position, joined.vertices.front().position};

        for(const assets::MeshVertex& vertex : joined.vertices)
            area = math::merge(area, {vertex.position, vertex.position});

        const std::vector<uint32_t> fixed = findSharedCorners(joined, findNeighbours(origin, area, neighbours));
        std::optional<assets::MeshData> mesh = FarSimplifier(joined, fixed).simplify(cancelled);

        if(!mesh)
            return std::nullopt;

        if(mesh->indices.empty())
            return FarVersion{};

        mesh->name = place.getName();
        assets::MeshPacker packer(*mesh);
        packer.snapPositions();
        assets::TextureDensity::measure(*mesh);
        assets::MeshOptimizer(*mesh).reorder();

        version.mesh = packer.pack();
        removeUnused(version);
        return version;
    }

    assets::MeshVertex FarMaker::place(const assets::MeshVertex& vertex, const math::Mat4& matrix, const math::Mat3& normalMatrix)
    {
        constexpr float k_stepsPerMetre = 512.0f;

        const math::Vec3 position(matrix * math::Vec4(vertex.position, 1.0f));
        const math::Vec3 normal = normalMatrix * vertex.normal;
        const float length = math::length(normal);

        return {glm::round(position * k_stepsPerMetre) / k_stepsPerMetre, length > 0.0f ? normal / length : math::Vec3(0.0f, 1.0f, 0.0f), vertex.uv};
    }

    void FarMaker::add(const assets::MeshData& surface, const math::Mat4& matrix, std::vector<assets::MeshVertex>& vertices, std::vector<uint32_t>& indices)
    {
        const auto first = static_cast<uint32_t>(vertices.size());
        const bool isMirrored = math::isMirrored(matrix);
        const math::Mat3 normalMatrix = glm::transpose(math::inverse(math::Mat3(matrix)));

        for(const assets::MeshVertex& vertex : surface.vertices)
            vertices.push_back(place(vertex, matrix, normalMatrix));

        for(size_t i = 0; i < surface.indices.size(); i += 3)
        {
            const uint32_t a = first + surface.indices[i];
            const uint32_t b = first + surface.indices[i + (isMirrored ? 2 : 1)];
            const uint32_t c = first + surface.indices[i + (isMirrored ? 1 : 2)];
            const bool isLine = vertices[a].position == vertices[b].position || vertices[b].position == vertices[c].position || vertices[c].position == vertices[a].position;

            if(!isLine)
                indices.insert(indices.end(), {a, b, c});
        }
    }

    uint64_t FarMaker::findSpot(const math::Vec3& position)
    {
        constexpr float k_spotsPerMetre = 50.0f;
        constexpr uint64_t k_axisMask = 0x1FFFFF;
        constexpr int k_axisBits = 21;

        uint64_t spot = 0;

        for(int axis = 0; axis < 3; ++axis)
            spot = spot << k_axisBits | (static_cast<uint64_t>(std::llround(position[axis] * k_spotsPerMetre)) & k_axisMask);

        return spot;
    }

    assets::MeshData FarMaker::join(const math::Vec3& origin, std::span<const FarObject> objects, std::vector<FarMaterial>& materials) const
    {
        assets::MeshData joined;
        std::map<std::tuple<uint64_t, std::string, uint64_t>, size_t> numbers;
        std::vector<std::vector<uint32_t>> indices;

        for(const FarObject& object : objects)
        {
            math::Mat4 matrix = object.matrix;
            matrix[3] -= math::Vec4(origin, 0.0f);

            if(math::determinant(math::Mat3(matrix)) == 0.0f)
                continue;

            for(const auto& [material, surface] : m_meshes.findSurfaces(object))
            {
                const auto own = object.ownMaterials.find(material);
                const FarMaterial used{object.model, material, own != object.ownMaterials.end() ? own->second : assets::AssetId{}};
                const auto [number, isNew] = numbers.try_emplace({used.model.value, used.name, used.file.value}, materials.size());

                if(isNew)
                {
                    materials.push_back(used);
                    indices.emplace_back();
                }

                add(*surface, matrix, joined.vertices, indices[number->second]);
            }
        }

        for(size_t i = 0; i < indices.size(); ++i)
        {
            if(indices[i].empty())
                continue;

            assets::MeshPart& part = joined.parts.emplace_back();
            part.materialIndex = static_cast<uint32_t>(i);
            part.indexOffset = static_cast<uint32_t>(joined.indices.size());
            part.indexCount = static_cast<uint32_t>(indices[i].size());
            joined.indices.insert(joined.indices.end(), indices[i].begin(), indices[i].end());
        }

        return joined;
    }

    assets::MeshData FarMaker::findNeighbours(const math::Vec3& origin, const math::AABB& area, std::span<const FarObject> neighbours) const
    {
        constexpr float k_margin = 0.02f;

        const math::AABB reach{area.min + origin - k_margin, area.max + origin + k_margin};
        assets::MeshData near;

        for(const FarObject& object : neighbours)
        {
            const std::optional<math::AABB> bounds = m_meshes.findBounds(object);

            if(!bounds || !math::intersects(*bounds, reach) || math::determinant(math::Mat3(object.matrix)) == 0.0f)
                continue;

            math::Mat4 matrix = object.matrix;
            matrix[3] -= math::Vec4(origin, 0.0f);

            for(const FarMeshes::MaterialSurface& surface : m_meshes.findSurfaces(object))
            {
                assets::MeshPart part;
                part.indexOffset = static_cast<uint32_t>(near.indices.size());
                add(*surface.surface, matrix, near.vertices, near.indices);
                part.indexCount = static_cast<uint32_t>(near.indices.size()) - part.indexOffset;
                near.parts.push_back(part);
            }
        }

        return near;
    }

    std::vector<uint32_t> FarMaker::findSharedCorners(const assets::MeshData& joined, const assets::MeshData& neighbours) const
    {
        constexpr uint32_t k_shared = 0xFFFFFFFF;

        std::unordered_map<uint64_t, uint32_t> owners;

        for(const assets::OpenCorner& corner : assets::findOpenCorners(neighbours))
            owners.emplace(findSpot(neighbours.vertices[corner.vertex].position), k_shared);

        const std::vector<assets::OpenCorner> corners = assets::findOpenCorners(joined);

        for(const assets::OpenCorner& corner : corners)
        {
            const auto [owner, isNew] = owners.try_emplace(findSpot(joined.vertices[corner.vertex].position), corner.part);

            if(!isNew && owner->second != corner.part)
                owner->second = k_shared;
        }

        std::vector<uint32_t> shared;

        for(const assets::OpenCorner& corner : corners)
        {
            if(owners.at(findSpot(joined.vertices[corner.vertex].position)) == k_shared)
                shared.push_back(corner.vertex);
        }

        return shared;
    }

    void FarMaker::removeUnused(FarVersion& version)
    {
        std::vector<FarMaterial> used;

        for(assets::MeshPart& part : version.mesh.parts)
        {
            used.push_back(std::move(version.materials[part.materialIndex]));
            part.materialIndex = static_cast<uint32_t>(used.size() - 1);
        }

        version.materials = std::move(used);
    }
} //namespace vlx::engine
