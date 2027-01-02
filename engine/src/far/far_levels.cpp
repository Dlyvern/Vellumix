#include "far/far_levels.hpp"

#include "far/far_object.hpp"

#include "assets/mesh_packer.hpp"

#include <algorithm>
#include <cmath>
#include <iterator>
#include <utility>

namespace vlx::engine
{
    static constexpr uint32_t k_noVertex = UINT32_MAX;

    uint32_t FarLevels::choose(float allowedError)
    {
        constexpr float k_margin = 0.85f;
        const float steps = allowedError * k_margin / FarVersion::k_error;
        return steps >= 2.0f ? static_cast<uint32_t>(std::min(std::log2(steps), static_cast<float>(k_count - 1))) : 0;
    }

    void FarLevels::removeFiner(assets::PackedMesh& mesh, uint32_t level)
    {
        constexpr float k_rounding = 1.01f;
        const float allowedError = std::ldexp(FarVersion::k_error, static_cast<int>(level)) * k_rounding;

        if(std::ranges::none_of(mesh.parts, [allowedError](const assets::MeshPart& part) { return !part.levels.empty() && part.levels.front().error <= allowedError; }))
            return;

        Kept kept;
        kept.newVertices.assign(mesh.vertices.size(), k_noVertex);

        for(assets::MeshPart& part : mesh.parts)
        {
            const auto tooCoarse = std::ranges::find_if(part.levels, [allowedError](const assets::MeshLevel& coarser) { return coarser.error > allowedError; });

            if(tooCoarse != part.levels.begin())
            {
                const assets::MeshLevel& first = *std::prev(tooCoarse);
                part.indexOffset = first.indexOffset;
                part.indexCount = first.indexCount;
                part.groups = first.groups;
                part.levels.erase(part.levels.begin(), tooCoarse);
            }

            keep(mesh, kept, part.indexOffset, part.indexCount, part.groups);

            for(assets::MeshLevel& coarser : part.levels)
                keep(mesh, kept, coarser.indexOffset, coarser.indexCount, coarser.groups);
        }

        mesh.vertices = std::move(kept.vertices);
        mesh.groups = std::move(kept.groups);
        setIndices(mesh, std::move(kept.indices));
    }

    void FarLevels::keep(const assets::PackedMesh& mesh, Kept& kept, uint32_t& indexOffset, uint32_t indexCount, assets::GroupRange& groups)
    {
        const uint32_t firstIndex = std::exchange(indexOffset, static_cast<uint32_t>(kept.indices.size()));

        for(uint32_t index = firstIndex; index < firstIndex + indexCount; ++index)
        {
            const uint32_t vertex = assets::MeshPacker::unpackIndex(mesh, index);
            uint32_t& newVertex = kept.newVertices[vertex];

            if(newVertex == k_noVertex)
            {
                newVertex = static_cast<uint32_t>(kept.vertices.size());
                kept.vertices.push_back(mesh.vertices[vertex]);
            }

            kept.indices.push_back(newVertex);
        }

        const auto firstGroup = mesh.groups.begin() + groups.first;
        groups.first = static_cast<uint32_t>(kept.groups.size());
        kept.groups.insert(kept.groups.end(), firstGroup, firstGroup + groups.count);
    }

    void FarLevels::setIndices(assets::PackedMesh& mesh, std::vector<uint32_t> indices)
    {
        constexpr size_t k_maxShortVertices = 65536;
        mesh.hasShortIndices = mesh.vertices.size() <= k_maxShortVertices;

        if(!mesh.hasShortIndices)
        {
            mesh.indexWords = std::move(indices);
            return;
        }

        mesh.indexWords.assign((indices.size() + 1) / 2, 0);

        for(size_t i = 0; i < indices.size(); ++i)
            mesh.indexWords[i / 2] |= indices[i] << (i % 2 * 16);
    }
} //namespace vlx::engine
