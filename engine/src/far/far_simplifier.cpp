#include "far/far_simplifier.hpp"

#include "far/far_object.hpp"

#include <meshoptimizer.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <utility>

namespace vlx::engine
{
    static constexpr float k_sharpEdge = 35.0f;

    FarSimplifier::FarSimplifier(const assets::MeshData& joined, std::span<const uint32_t> fixedCorners) : m_joined(joined), m_samePosition(joined.vertices.size()), m_flags(joined.vertices.size(), 0)
    {
        meshopt_generatePositionRemap(m_samePosition.data(), &joined.vertices.front().position.x, joined.vertices.size(), sizeof(assets::MeshVertex));
        std::vector<bool> isFixed(joined.vertices.size());

        for(const uint32_t corner : fixedCorners)
            isFixed[m_samePosition[corner]] = true;

        for(size_t i = 0; i < m_flags.size(); ++i)
        {
            if(isFixed[m_samePosition[i]])
                m_flags[i] = meshopt_SimplifyVertex_Lock;
        }
    }

    std::optional<assets::MeshData> FarSimplifier::simplify(const std::atomic<bool>& cancelled)
    {
        constexpr int k_levels = 4;
        constexpr double k_maxKeptTriangles = 0.85;

        m_result = {};
        m_vertices.clear();

        for(const assets::MeshPart& source : m_joined.parts)
        {
            if(cancelled)
                return std::nullopt;

            const std::span<const uint32_t> original = std::span(m_joined.indices).subspan(source.indexOffset, source.indexCount);
            std::vector<uint32_t> indices = simplify(original, FarVersion::k_error);

            if(indices.empty())
                continue;

            assets::MeshPart part;
            part.materialIndex = source.materialIndex;
            part.indexCount = static_cast<uint32_t>(indices.size());
            part.indexOffset = add(indices);

            float error = FarVersion::k_error;

            for(int level = 0; level < k_levels && !cancelled; ++level)
            {
                error *= 2.0f;
                std::vector<uint32_t> fewer = simplify(original, error);

                if(fewer.empty())
                    break;

                if(static_cast<double>(fewer.size()) > static_cast<double>(indices.size()) * k_maxKeptTriangles)
                    continue;

                indices = std::move(fewer);
                part.levels.push_back({add(indices), static_cast<uint32_t>(indices.size()), error, {}});
            }

            m_result.parts.push_back(std::move(part));
        }

        return std::move(m_result);
    }

    std::vector<uint32_t> FarSimplifier::simplify(std::span<const uint32_t> indices, float allowedError) const
    {
        static_assert(offsetof(assets::MeshVertex, uv) == offsetof(assets::MeshVertex, normal) + sizeof(math::Vec3), "The simplifier reads normal and uv as five floats in a row");

        constexpr unsigned int k_options = meshopt_SimplifyErrorAbsolute | meshopt_SimplifySparse | meshopt_SimplifyPrune | meshopt_SimplifyPermissive;

        const assets::MeshVertex& first = m_joined.vertices.front();
        const std::array<float, 5> weights = findWeights(indices, allowedError);
        std::vector<uint32_t> simplified(indices.size());

        simplified.resize(meshopt_simplifyWithAttributes(simplified.data(), indices.data(), indices.size(),
            &first.position.x, m_joined.vertices.size(), sizeof(assets::MeshVertex),
            &first.normal.x, sizeof(assets::MeshVertex), weights.data(), weights.size(),
            m_flags.data(), 0, allowedError, k_options, nullptr));

        return simplified;
    }

    std::array<float, 5> FarSimplifier::findWeights(std::span<const uint32_t> indices, float allowedError) const
    {
        constexpr float k_normalWeight = 4.0f;
        constexpr double k_maxTextureWeight = 100.0;

        math::Vec3 smallest = m_joined.vertices[indices.front()].position;
        math::Vec3 largest = smallest;
        double surface = 0.0;
        double textureSurface = 0.0;

        for(size_t i = 0; i < indices.size(); i += 3)
        {
            const std::array<const assets::MeshVertex*, 3> corners{&m_joined.vertices[indices[i]], &m_joined.vertices[indices[i + 1]], &m_joined.vertices[indices[i + 2]]};
            const math::Vec2 side = corners[1]->uv - corners[0]->uv;
            const math::Vec2 otherSide = corners[2]->uv - corners[0]->uv;

            surface += math::length(math::cross(corners[1]->position - corners[0]->position, corners[2]->position - corners[0]->position));
            textureSurface += std::abs(side.x * otherSide.y - side.y * otherSide.x);

            for(const assets::MeshVertex* corner : corners)
            {
                smallest = math::min(smallest, corner->position);
                largest = math::max(largest, corner->position);
            }
        }

        const math::Vec3 size = largest - smallest;
        const double extent = std::max({size.x, size.y, size.z});

        if(extent <= 0.0)
            return {};

        const auto normal = static_cast<float>(k_normalWeight * allowedError / extent);
        const auto texture = textureSurface > 0.0 ? static_cast<float>(std::min(std::sqrt(surface / textureSurface) / extent, k_maxTextureWeight)) : 0.0f;
        return {normal, normal, normal, texture, texture};
    }

    uint32_t FarSimplifier::add(std::span<const uint32_t> indices)
    {
        const float sharp = std::cos(math::radians(k_sharpEdge));
        const std::vector<Face> faces = findFaces(indices);
        const auto offset = static_cast<uint32_t>(m_result.indices.size());

        for(size_t i = 0; i < indices.size(); i += 3)
        {
            const math::Vec3& corner = m_joined.vertices[indices[i]].position;
            const math::Vec3 facing = math::cross(m_joined.vertices[indices[i + 1]].position - corner, m_joined.vertices[indices[i + 2]].position - corner);
            const float length = math::length(facing);

            for(size_t k = i; k < i + 3; ++k)
            {
                const uint32_t vertex = indices[k];
                const math::Vec3 direction = length > 0.0f ? facing / length : m_joined.vertices[vertex].normal;
                const bool isRight = math::dot(m_joined.vertices[vertex].normal, direction) >= sharp;
                m_result.indices.push_back(addVertex(vertex, isRight ? std::nullopt : std::optional(findNormal(faces, m_samePosition[vertex], direction))));
            }
        }

        return offset;
    }

    uint32_t FarSimplifier::addVertex(uint32_t joinedVertex, const std::optional<math::Vec3>& normal)
    {
        constexpr uint64_t k_unchanged = 0xFFFFFFFF;

        uint64_t key = k_unchanged;

        if(normal)
        {
            const math::Vec3 steps = glm::round((*normal + 1.0f) * 100.0f);
            key = static_cast<uint64_t>(steps.x) | static_cast<uint64_t>(steps.y) << 8 | static_cast<uint64_t>(steps.z) << 16;
        }

        const auto [number, isNew] = m_vertices.try_emplace(uint64_t{joinedVertex} << 32 | key, static_cast<uint32_t>(m_result.vertices.size()));

        if(isNew)
        {
            assets::MeshVertex vertex = m_joined.vertices[joinedVertex];
            vertex.normal = normal.value_or(vertex.normal);
            m_result.vertices.push_back(vertex);
        }

        return number->second;
    }

    std::vector<FarSimplifier::Face> FarSimplifier::findFaces(std::span<const uint32_t> indices) const
    {
        std::vector<Face> faces;
        faces.reserve(indices.size());

        for(size_t i = 0; i < indices.size(); i += 3)
        {
            const math::Vec3& corner = m_joined.vertices[indices[i]].position;
            const math::Vec3 normal = math::cross(m_joined.vertices[indices[i + 1]].position - corner, m_joined.vertices[indices[i + 2]].position - corner);

            for(size_t k = i; k < i + 3; ++k)
                faces.push_back({m_samePosition[indices[k]], normal});
        }

        std::ranges::stable_sort(faces, {}, &Face::corner);
        return faces;
    }

    math::Vec3 FarSimplifier::findNormal(std::span<const Face> faces, uint32_t corner, const math::Vec3& direction)
    {
        const float sharp = std::cos(math::radians(k_sharpEdge));
        math::Vec3 sum = direction * 1e-6f;

        for(const Face& face : std::ranges::equal_range(faces, corner, {}, &Face::corner))
        {
            const float length = math::length(face.normal);

            if(length > 0.0f && math::dot(face.normal, direction) >= sharp * length)
                sum += face.normal;
        }

        return math::normalize(sum);
    }
} //namespace vlx::engine
