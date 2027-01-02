#ifndef VLX_ENGINE_TERRAIN_MESHES_HPP
#define VLX_ENGINE_TERRAIN_MESHES_HPP

#include "terrain_shapes.hpp"

#include "engine/asset_store.hpp"
#include "engine/assets/model_data.hpp"
#include "engine/components/terrain.hpp"
#include "engine/components/terrain_generator.hpp"
#include "engine/scene.hpp"

#include "vellumix/core/thread_pool.hpp"

#include <future>
#include <optional>
#include <span>
#include <vector>

namespace vlx::engine
{
    class TerrainMeshes
    {
    public:
        TerrainMeshes(AssetStore& assets, core::ThreadPool& threadPool);

        void update(std::span<Scene* const> scenes);
        bool isBusy() const;

        const assets::PackedMesh* findFinished();
        void complete(std::optional<Mesh> mesh);
        MaterialId getMaterial();

        void clear();

    private:
        struct Recipe
        {
            float size{0.0f};
            float textureSize{1.0f};
            std::optional<components::TerrainGenerator> generator;
            TerrainShapes shapes;

            bool operator==(const Recipe&) const = default;
        };

        struct Ground
        {
            Recipe recipe;
            MeshId mesh;
            bool isUsed{false};
        };

        struct Job
        {
            Recipe recipe;
            std::vector<Entity> terrains;
            std::future<assets::PackedMesh> future;
            std::optional<assets::PackedMesh> mesh;
        };

        static Recipe makeRecipe(Entity entity, const components::Terrain& terrain);
        static float limit(float value, float smallest, float largest);
        static assets::PackedMesh makeMesh(const Recipe& recipe, core::ThreadPool& threadPool);
        static assets::PackedMesh makeFlatMesh(float size, float textureSize);

        void removeLost(std::span<Scene* const> scenes);
        void showGround(Entity entity, const Recipe& recipe);
        void startJob();
        void removeUnused();

        AssetStore& m_assets;
        core::ThreadPool& m_threadPool;
        MaterialId m_material;
        std::vector<Ground> m_grounds;
        std::vector<Entity> m_terrains;
        std::vector<Entity> m_waiting;
        std::optional<Job> m_job;
    };
} //namespace vlx::engine

#endif //VLX_ENGINE_TERRAIN_MESHES_HPP
