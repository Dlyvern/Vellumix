#include "terrain_meshes.hpp"

#include "assets/mesh_optimizer.hpp"
#include "assets/mesh_packer.hpp"
#include "assets/texture_density.hpp"
#include "terrain_heights.hpp"
#include "terrain_hills.hpp"
#include "terrain_mesh_builder.hpp"

#include "engine/components/static_mesh.hpp"
#include "engine/primitives.hpp"

#include <algorithm>
#include <chrono>
#include <optional>
#include <utility>

namespace vlx::engine
{
    TerrainMeshes::TerrainMeshes(AssetStore& assets, core::ThreadPool& threadPool) : m_assets(assets), m_threadPool(threadPool)
    {

    }

    void TerrainMeshes::update(std::span<Scene* const> scenes)
    {
        removeLost(scenes);
        m_terrains.clear();
        m_waiting.clear();

        for(Scene* scene : scenes)
        {
            scene->each<components::Terrain>([this](Entity entity, const components::Terrain& terrain)
            {
                showGround(entity, makeRecipe(entity, terrain));
                m_terrains.push_back(entity);
            });
        }

        startJob();
        removeUnused();
    }

    bool TerrainMeshes::isBusy() const
    {
        return m_job.has_value();
    }

    const assets::PackedMesh* TerrainMeshes::findFinished()
    {
        if(!m_job)
            return nullptr;

        if(!m_job->mesh)
        {
            if(m_job->future.wait_for(std::chrono::seconds(0)) != std::future_status::ready)
                return nullptr;

            m_job->mesh = m_job->future.get();
        }

        return &*m_job->mesh;
    }

    void TerrainMeshes::complete(std::optional<Mesh> mesh)
    {
        Ground& ground = m_grounds.emplace_back(Ground{.recipe = m_job->recipe});

        if(mesh)
        {
            mesh->isTerrain = true;
            ground.mesh = m_assets.add(std::move(*mesh));

            for(Entity entity : m_job->terrains)
                entity.add<components::StaticMesh>(components::StaticMesh{ground.mesh});
        }

        m_job.reset();
    }

    MaterialId TerrainMeshes::getMaterial()
    {
        if(!m_material.valid())
        {
            Material material;
            material.name = components::Terrain::k_material;
            material.baseColorFactor = math::Vec4(0.5f, 0.5f, 0.5f, 1.0f);
            material.roughness = 1.0f;
            m_material = m_assets.add(std::move(material));
        }

        return m_material;
    }

    void TerrainMeshes::clear()
    {
        m_material = {};
        m_grounds.clear();
        m_terrains.clear();
        m_waiting.clear();
        m_job.reset();
    }

    TerrainMeshes::Recipe TerrainMeshes::makeRecipe(Entity entity, const components::Terrain& terrain)
    {
        using Generator = components::TerrainGenerator;

        Recipe recipe;
        recipe.size = limit(terrain.size, components::Terrain::k_smallestSize, components::Terrain::k_largestSize);
        recipe.textureSize = limit(terrain.textureSize, components::Terrain::k_smallestTexture, components::Terrain::k_largestTexture);

        if(const auto* generator = entity.get<Generator>())
            recipe.generator = Generator{limit(generator->height, 0.0f, Generator::k_largestHeight), limit(generator->hillSize, Generator::k_smallestHill, Generator::k_largestHill), generator->seed};

        const math::Mat4 toTerrain = math::inverse(entity.getWorldMatrix());

        entity.getScene()->each<components::TerrainShape>([&](Entity owner, const components::TerrainShape& shape)
        {
            recipe.shapes.add(shape, toTerrain * shape.getPlace(owner.getWorldMatrix()), recipe.size);
        });

        return recipe;
    }

    float TerrainMeshes::limit(float value, float smallest, float largest)
    {
        return value >= smallest ? std::min(value, largest) : smallest;
    }

    assets::PackedMesh TerrainMeshes::makeMesh(const Recipe& recipe, core::ThreadPool& threadPool)
    {
        if(!recipe.generator && recipe.shapes.isEmpty())
            return makeFlatMesh(recipe.size, recipe.textureSize);

        TerrainHeights heights(recipe.size);
        const std::optional<TerrainHills> hills = recipe.generator ? std::optional<TerrainHills>(*recipe.generator) : std::nullopt;
        const uint32_t pointsPerSide = heights.getPointsPerSide();

        threadPool.forEach(pointsPerSide, [&](uint32_t row)
        {
            for(uint32_t column = 0; hills && column < pointsPerSide; ++column)
                heights.set(column, row, hills->getHeight(heights.getPlace(column, row)));

            recipe.shapes.changeRow(heights, row);
        });

        return TerrainMeshBuilder(heights, recipe.textureSize, threadPool).build();
    }

    assets::PackedMesh TerrainMeshes::makeFlatMesh(float size, float textureSize)
    {
        assets::MeshData plane = Primitives::plane(size);

        for(assets::MeshVertex& vertex : plane.vertices)
            vertex.uv = (vertex.uv + size * 0.5f) / textureSize;

        assets::MeshPacker packer(plane);

        packer.snapPositions();
        assets::TextureDensity::measure(plane);
        assets::MeshOptimizer(plane).reorder();
        return packer.pack();
    }

    void TerrainMeshes::removeLost(std::span<Scene* const> scenes)
    {
        const auto isOpen = [scenes](Entity entity) { return std::ranges::find(scenes, entity.getScene()) != scenes.end() && entity.isValid(); };

        if(m_job)
            std::erase_if(m_job->terrains, [&isOpen](Entity entity) { return !isOpen(entity) || !entity.get<components::Terrain>(); });

        for(Entity entity : m_terrains)
        {
            if(!isOpen(entity) || entity.get<components::Terrain>())
                continue;

            const auto* staticMesh = entity.get<components::StaticMesh>();

            if(staticMesh && std::ranges::find(m_grounds, staticMesh->mesh, &Ground::mesh) != m_grounds.end())
                entity.remove<components::StaticMesh>();
        }
    }

    void TerrainMeshes::showGround(Entity entity, const Recipe& recipe)
    {
        const auto* staticMesh = entity.get<components::StaticMesh>();
        const MeshId shown = staticMesh ? staticMesh->mesh : MeshId{};
        const auto wanted = std::ranges::find(m_grounds, recipe, &Ground::recipe);

        if(wanted == m_grounds.end())
            m_waiting.push_back(entity);
        else
            wanted->isUsed = true;

        if(wanted != m_grounds.end() && wanted->mesh.valid())
        {
            if(shown != wanted->mesh)
                entity.add<components::StaticMesh>(components::StaticMesh{wanted->mesh});

            return;
        }

        if(const auto kept = std::ranges::find(m_grounds, shown, &Ground::mesh); kept != m_grounds.end())
            kept->isUsed = true;
    }

    void TerrainMeshes::startJob()
    {
        if(m_job || m_waiting.empty())
            return;

        const Recipe recipe = makeRecipe(m_waiting.front(), *m_waiting.front().get<components::Terrain>());
        Job& job = m_job.emplace(Job{.recipe = recipe});

        for(Entity entity : m_waiting)
        {
            if(makeRecipe(entity, *entity.get<components::Terrain>()) == recipe)
                job.terrains.push_back(entity);
        }

        job.future = m_threadPool.submit([recipe, &threadPool = m_threadPool]
        {
            assets::PackedMesh mesh = makeMesh(recipe, threadPool);
            mesh.name = "Terrain";
            return mesh;
        });
    }

    void TerrainMeshes::removeUnused()
    {
        std::erase_if(m_grounds, [this](Ground& ground)
        {
            if(std::exchange(ground.isUsed, false))
                return false;

            m_assets.remove(ground.mesh);
            return true;
        });
    }
} //namespace vlx::engine
