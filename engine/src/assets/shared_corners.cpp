#include "assets/shared_corners.hpp"

#include "vellumix/math/math.hpp"

#include <meshoptimizer.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <numeric>

namespace vlx::engine::assets
{
    std::vector<OpenCorner> findOpenCorners(const MeshData& mesh)
    {
        struct Edge
        {
            uint32_t to{0};
            uint32_t part{0};

            bool operator==(const Edge&) const = default;
        };

        if(mesh.indices.empty())
            return {};

        std::vector<unsigned int> samePosition(mesh.vertices.size());
        meshopt_generatePositionRemap(samePosition.data(), &mesh.vertices.front().position.x, mesh.vertices.size(), sizeof(MeshVertex));

        std::vector<uint32_t> firstEdge(mesh.vertices.size() + 1, 0);

        for(const uint32_t index : mesh.indices)
            ++firstEdge[samePosition[index] + 1];

        std::partial_sum(firstEdge.begin(), firstEdge.end(), firstEdge.begin());

        const auto forEachEdge = [&](const auto& visit)
        {
            for(uint32_t part = 0; part < mesh.parts.size(); ++part)
            {
                const uint32_t end = mesh.parts[part].indexOffset + mesh.parts[part].indexCount;

                for(uint32_t first = mesh.parts[part].indexOffset; first < end; first += 3)
                {
                    for(uint32_t corner = 0; corner < 3; ++corner)
                        visit(samePosition[mesh.indices[first + corner]], Edge{samePosition[mesh.indices[first + (corner + 1) % 3]], part});
                }
            }
        };

        std::vector<Edge> edges(mesh.indices.size());
        std::vector<uint32_t> nextEdge(firstEdge.begin(), firstEdge.end() - 1);
        forEachEdge([&](uint32_t from, const Edge& edge) { edges[nextEdge[from]++] = edge; });

        std::vector<OpenCorner> corners;

        forEachEdge([&](uint32_t from, const Edge& edge)
        {
            const auto begin = edges.begin() + firstEdge[edge.to];
            const auto end = edges.begin() + firstEdge[edge.to + 1];

            if(std::find(begin, end, Edge{from, edge.part}) != end)
                return;

            corners.push_back({from, edge.part});
            corners.push_back({edge.to, edge.part});
        });

        std::sort(corners.begin(), corners.end());
        corners.erase(std::unique(corners.begin(), corners.end()), corners.end());
        return corners;
    }

    std::vector<std::vector<uint32_t>> findSharedCorners(const ModelData& model, std::span<const std::vector<OpenCorner>> openCorners)
    {
        constexpr float k_cellsPerMetre = 1000.0f;
        constexpr uint32_t k_world = 0xFFFFFFFFu;

        struct PlacedCorner
        {
            uint64_t place{0};
            uint32_t mesh{0};
            OpenCorner corner;
        };

        std::vector<uint32_t> uses(model.meshes.size(), 0);
        std::vector<const MeshInstance*> instances(model.meshes.size(), nullptr);

        for(const MeshInstance& instance : model.instances)
        {
            ++uses[instance.meshIndex];
            instances[instance.meshIndex] = &instance;
        }

        const auto combine = [](uint64_t hash, int64_t value)
        {
            hash = (hash ^ static_cast<uint64_t>(value)) * 0x9E3779B97F4A7C15ull;
            return hash ^ (hash >> 32);
        };

        const auto getPlace = [&](uint32_t mesh, uint32_t vertex)
        {
            if(uses[mesh] != 1)
                return combine(combine(0, mesh), vertex);

            const MeshInstance& instance = *instances[mesh];
            const math::Vec3 position = (instance.position + instance.rotation * (instance.scale * model.meshes[mesh].vertices[vertex].position)) * k_cellsPerMetre;

            return combine(combine(combine(combine(0, k_world), std::llround(position.x)), std::llround(position.y)), std::llround(position.z));
        };

        std::vector<PlacedCorner> corners;
        corners.reserve(std::accumulate(openCorners.begin(), openCorners.end(), size_t(0), [](size_t count, const std::vector<OpenCorner>& open) { return count + open.size(); }));

        for(uint32_t mesh = 0; mesh < openCorners.size(); ++mesh)
        {
            for(const OpenCorner& corner : openCorners[mesh])
                corners.push_back({getPlace(mesh, corner.vertex), mesh, corner});
        }

        std::sort(corners.begin(), corners.end(), [](const PlacedCorner& a, const PlacedCorner& b) { return a.place < b.place; });

        std::vector<std::vector<uint32_t>> shared(model.meshes.size());

        for(auto first = corners.begin(); first != corners.end();)
        {
            const auto last = std::find_if(first, corners.end(), [&](const PlacedCorner& other) { return other.place != first->place; });
            const bool isShared = std::any_of(first, last, [&](const PlacedCorner& other) { return other.mesh != first->mesh || other.corner.part != first->corner.part; });

            for(; first != last; ++first)
            {
                if(isShared)
                    shared[first->mesh].push_back(first->corner.vertex);
            }
        }

        return shared;
    }
} //namespace vlx::engine::assets
