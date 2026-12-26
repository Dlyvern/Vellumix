#ifndef VLX_ENGINE_MODEL_LOADER_HPP
#define VLX_ENGINE_MODEL_LOADER_HPP

#include "engine/asset_store.hpp"
#include "engine/assets/asset_database.hpp"
#include "engine/assets/asset_meta.hpp"
#include "engine/assets/model_data.hpp"
#include "engine/geometry_buffer.hpp"

#include "vellumix/core/thread_pool.hpp"
#include "vellumix/gpu/device.hpp"

#include <cstdint>
#include <filesystem>
#include <future>
#include <memory>
#include <span>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace vlx::engine
{
    struct Model
    {
        std::vector<MeshId> meshes;
        std::vector<assets::MeshInstance> instances;
    };

    class ModelLoader
    {
    public:
        ModelLoader(gpu::Device& device, AssetStore& assets, const assets::AssetDatabase& database, core::ThreadPool& threadPool);
        ModelLoader(const ModelLoader&) = delete;
        ModelLoader& operator=(const ModelLoader&) = delete;

        const Model* load(const std::filesystem::path& path);
        const Model* load(assets::AssetId id);
        MeshId loadPrimitive(Primitive primitive);
        void unloadAll();

        MeshId findMesh(const Model& model, std::string_view name) const;

    private:
        struct PreparedMesh
        {
            assets::MeshData mesh;
            float keptSurface{1.0f};
        };

        std::vector<std::vector<uint32_t>> findSharedCorners(const assets::ModelData& model);
        std::vector<std::future<PreparedMesh>> prepareMeshes(assets::ModelData& model, const assets::AssetMeta& meta);
        std::vector<assets::MeshData> collectMeshes(std::vector<std::future<PreparedMesh>> preparing, const std::filesystem::path& path) const;

        bool upload(const std::filesystem::path& path, Model& out);
        bool uploadMeshes(std::span<const assets::MeshData> meshes, std::span<const MaterialId> materials, std::vector<Mesh>& out);

        gpu::Device& m_device;
        AssetStore& m_assets;
        const assets::AssetDatabase& m_database;
        core::ThreadPool& m_threadPool;
        std::shared_ptr<GeometryBuffer> m_geometry;
        std::unordered_map<std::filesystem::path, Model> m_models;
        std::unordered_map<Primitive, MeshId> m_primitives;
    };
} //namespace vlx::engine

#endif //VLX_ENGINE_MODEL_LOADER_HPP
