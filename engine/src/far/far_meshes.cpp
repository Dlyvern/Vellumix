#include "far/far_meshes.hpp"

#include "far/far_simplifier.hpp"

#include "assets/mesh_packer.hpp"
#include "assets/shared_corners.hpp"

#include "engine/primitives.hpp"

#include <meshoptimizer.h>

#include <algorithm>
#include <cmath>
#include <stdexcept>
#include <utility>

namespace vlx::engine
{
    static constexpr float k_meshError = FarVersion::k_error * 0.5f;

    float FarMeshes::findScale(const math::Mat4& matrix)
    {
        return std::max({math::length(math::Vec3(matrix[0])), math::length(math::Vec3(matrix[1])), math::length(math::Vec3(matrix[2]))});
    }

    void FarMeshes::addPrimitive(Primitive primitive, float scale)
    {
        const float rounded = roundUp(scale);
        const auto [model, isNew] = m_primitives.try_emplace({primitive, rounded});

        if(!isNew)
            return;

        assets::MeshData mesh = Primitives::make(primitive);
        model->second.meshes.emplace(std::string(), readMesh(assets::MeshPacker(mesh).pack(), {rounded}));
        model->second.materials.emplace_back(Primitives::k_material);
    }

    bool FarMeshes::addModel(const assets::ModelCache& cache, const assets::ModelCacheKey& key, const Scales& scales, const std::atomic<bool>& cancelled)
    {
        Model model;

        const std::optional<std::vector<std::string>> materials = cache.readMeshes(key, [&](const assets::PackedMesh& mesh)
        {
            if(const auto found = scales.find(mesh.name); found != scales.end())
                model.meshes.emplace(mesh.name, readMesh(mesh, found->second));

            return !cancelled;
        });

        if(!materials)
            return false;

        model.materials = *materials;
        m_models.insert_or_assign(key.id, std::move(model));
        return true;
    }

    void FarMeshes::addModel(assets::AssetId id, const assets::ModelData& data, const Scales& scales)
    {
        Model model;

        for(const assets::PackedMesh& mesh : data.packedMeshes)
        {
            if(const auto found = scales.find(mesh.name); found != scales.end())
                model.meshes.emplace(mesh.name, readMesh(mesh, found->second));
        }

        for(const assets::MaterialData& material : data.materialsData)
            model.materials.push_back(material.name);

        m_models.insert_or_assign(id, std::move(model));
    }

    void FarMeshes::removeModel(assets::AssetId id)
    {
        m_models.erase(id);
    }

    bool FarMeshes::hasModel(assets::AssetId id) const
    {
        return m_models.contains(id);
    }

    std::optional<math::AABB> FarMeshes::findBounds(const FarObject& object) const
    {
        const Model* model = findModel(object);
        const Mesh* mesh = model ? findMesh(*model, object) : nullptr;
        return mesh ? std::optional(math::transform(mesh->bounds, object.matrix)) : std::nullopt;
    }

    std::vector<FarMeshes::MaterialSurface> FarMeshes::findSurfaces(const FarObject& object) const
    {
        const Model* model = findModel(object);
        const Mesh* mesh = model ? findMesh(*model, object) : nullptr;
        const float scale = findScale(object.matrix);

        std::vector<MaterialSurface> surfaces;

        if(!mesh || isTooSmall(mesh->bounds, scale))
            return surfaces;

        for(const Part& part : mesh->parts)
        {
            const auto surface = part.surfaces.find(roundUp(scale));

            if(surface != part.surfaces.end())
                surfaces.push_back({part.material < model->materials.size() ? model->materials[part.material] : std::string(), &surface->second});
        }

        return surfaces;
    }

    float FarMeshes::roundUp(float scale)
    {
        constexpr float k_stepsPerDouble = 2.0f;
        constexpr float k_tolerance = 0.01f;

        return std::exp2(std::ceil(std::log2(scale) * k_stepsPerDouble - k_tolerance) / k_stepsPerDouble);
    }

    size_t FarMeshes::chooseLevel(const assets::MeshPart& part, float scale)
    {
        const auto tooCoarse = std::ranges::find_if(part.levels, [scale](const assets::MeshLevel& level) { return level.error * scale > k_meshError; });
        return static_cast<size_t>(tooCoarse - part.levels.begin());
    }

    bool FarMeshes::isTooSmall(const math::AABB& bounds, float scale)
    {
        return math::length(bounds.max - bounds.min) * scale < FarVersion::k_error * 2.0f;
    }

    FarMeshes::Mesh FarMeshes::readMesh(const assets::PackedMesh& packed, const std::set<float>& scales)
    {
        Mesh mesh;
        mesh.bounds = packed.bounds;

        for(const assets::MeshPart& source : packed.parts)
        {
            Part& part = mesh.parts.emplace_back();
            part.material = source.materialIndex;

            for(const float scale : scales)
            {
                const float rounded = roundUp(scale);

                if(!isTooSmall(packed.bounds, scale) && !part.surfaces.contains(rounded))
                    part.surfaces.emplace(rounded, makeSurface(packed, source, rounded));
            }
        }

        return mesh;
    }

    assets::MeshData FarMeshes::makeSurface(const assets::PackedMesh& mesh, const assets::MeshPart& part, float scale)
    {
        const size_t level = chooseLevel(part, scale);
        assets::MeshData surface = level == 0 ? readSurface(mesh, part.indexOffset, part.indexCount) : readSurface(mesh, part.levels[level - 1].indexOffset, part.levels[level - 1].indexCount);

        if(surface.indices.empty())
            return surface;

        const bool loose = isLoose(surface);
        const float usedError = level == 0 || loose ? 0.0f : part.levels[level - 1].error;
        const std::vector<uint32_t> fixed = loose ? std::vector<uint32_t>() : findBorder(surface);

        surface.indices = FarSimplifier(surface, fixed).simplify(surface.indices, k_meshError / scale - usedError);
        surface.vertices.resize(meshopt_optimizeVertexFetch(surface.vertices.data(), surface.indices.data(), surface.indices.size(), surface.vertices.data(), surface.vertices.size(), sizeof(assets::MeshVertex)));
        return surface;
    }

    assets::MeshData FarMeshes::readSurface(const assets::PackedMesh& mesh, uint32_t indexOffset, uint32_t indexCount)
    {
        assets::MeshData surface;
        surface.indices.reserve(indexCount);
        std::unordered_map<uint32_t, uint32_t> numbers;

        for(uint32_t i = 0; i < indexCount; ++i)
        {
            const uint32_t vertex = assets::MeshPacker::unpackIndex(mesh, indexOffset + i);

            if(vertex >= mesh.vertices.size())
                throw std::out_of_range("a mesh points to a corner that it does not have");

            const auto [number, isNew] = numbers.try_emplace(vertex, static_cast<uint32_t>(surface.vertices.size()));

            if(isNew)
                surface.vertices.push_back(assets::MeshPacker::unpackVertex(mesh, vertex));

            surface.indices.push_back(number->second);
        }

        surface.parts.push_back({.indexOffset = 0, .indexCount = indexCount});
        return surface;
    }

    std::vector<uint32_t> FarMeshes::findBorder(const assets::MeshData& surface)
    {
        std::vector<uint32_t> border;

        for(const assets::OpenCorner& corner : assets::findOpenCorners(surface))
            border.push_back(corner.vertex);

        return border;
    }

    bool FarMeshes::isLoose(const assets::MeshData& surface)
    {
        constexpr size_t k_minPieces = 8;
        constexpr size_t k_maxTrianglesPerPiece = 32;

        std::vector<unsigned int> pieces(surface.vertices.size());
        meshopt_generatePositionRemap(pieces.data(), &surface.vertices.front().position.x, surface.vertices.size(), sizeof(assets::MeshVertex));

        const auto findPiece = [&pieces](uint32_t vertex)
        {
            while(pieces[vertex] != vertex)
                vertex = pieces[vertex] = pieces[pieces[vertex]];

            return vertex;
        };

        size_t count = 0;

        for(uint32_t i = 0; i < pieces.size(); ++i)
            count += pieces[i] == i;

        for(size_t i = 0; i < surface.indices.size(); ++i)
        {
            const uint32_t first = findPiece(surface.indices[i - i % 3]);
            const uint32_t other = findPiece(surface.indices[i]);

            if(first == other)
                continue;

            pieces[other] = first;
            --count;
        }

        return count >= k_minPieces && surface.indices.size() / 3 <= count * k_maxTrianglesPerPiece;
    }

    const FarMeshes::Model* FarMeshes::findModel(const FarObject& object) const
    {
        if(object.primitive != Primitive::None)
        {
            const auto primitive = m_primitives.find({object.primitive, roundUp(findScale(object.matrix))});
            return primitive != m_primitives.end() ? &primitive->second : nullptr;
        }

        const auto model = m_models.find(object.model);
        return model != m_models.end() ? &model->second : nullptr;
    }

    const FarMeshes::Mesh* FarMeshes::findMesh(const Model& model, const FarObject& object)
    {
        const auto mesh = model.meshes.find(object.mesh);
        return mesh != model.meshes.end() ? &mesh->second : nullptr;
    }
} //namespace vlx::engine
