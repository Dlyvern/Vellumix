#ifndef VLX_ENGINE_MODEL_LOADER_HPP
#define VLX_ENGINE_MODEL_LOADER_HPP

#include "engine/asset_store.hpp"
#include "engine/assets/asset_database.hpp"
#include "engine/assets/asset_meta.hpp"
#include "engine/assets/model_data.hpp"
#include "engine/assets/texture_data.hpp"
#include "engine/geometry_buffer.hpp"

#include "vellumix/core/thread_pool.hpp"
#include "vellumix/gpu/device.hpp"

#include <cstdint>
#include <filesystem>
#include <future>
#include <memory>
#include <optional>
#include <span>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace vlx::engine::assets
{
    class TextureCache;
    struct TextureImport;
} //namespace vlx::engine::assets

namespace vlx::engine
{
    class Scene;

    struct Model
    {
        std::vector<MeshId> meshes;
        std::vector<MaterialId> materials;
        std::vector<TextureId> textures;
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

        void setOpenScenes(std::vector<Scene*> scenes);
        void freeUnused();
        void unloadAll();

        void removeOutdatedImports();

        MeshId findMesh(const Model& model, std::string_view name) const;

    private:
        struct LoadedModel
        {
            Model model;
            uint64_t lastUse{0};
        };

        struct GeometryPlace
        {
            std::shared_ptr<GeometryBuffer> buffer;
            GeometryRange range;
        };

        using LoadedModels = std::unordered_map<std::filesystem::path, LoadedModel>;
        using GeometryBuffers = std::vector<std::weak_ptr<GeometryBuffer>>;

        struct PreparedMesh
        {
            assets::MeshData mesh;
            float keptSurface{1.0f};
        };

        struct ImportedTexture
        {
            assets::TextureData data;
            bool cached{false};
        };

        std::vector<std::vector<uint32_t>> findSharedCorners(const assets::ModelData& model);
        std::vector<std::future<PreparedMesh>> prepareMeshes(assets::ModelData& model, const assets::AssetMeta& meta);
        std::vector<assets::MeshData> collectMeshes(std::vector<std::future<PreparedMesh>> preparing, const std::filesystem::path& path) const;

        static std::vector<std::optional<assets::TextureImport>> findTextureImports(const assets::ModelData& model);
        static std::optional<ImportedTexture> importTexture(const assets::TextureCache& cache, const std::filesystem::path& path, const assets::TextureImport& settings);

        bool upload(const std::filesystem::path& path, Model& out);
        bool uploadMeshes(std::span<const assets::MeshData> meshes, std::span<const MaterialId> materials, GeometryBuffers& buffers, std::vector<Mesh>& out);
        std::optional<GeometryPlace> findPlace(const assets::MeshData& mesh, size_t vertexCount, size_t indexCount, GeometryBuffers& buffers);

        bool fitsInMemory(uint64_t bytes) const;
        bool makeRoom(uint64_t bytes);
        LoadedModels::iterator findOldestUnused();
        void remove(const Model& model);

        gpu::Device& m_device;
        AssetStore& m_assets;
        const assets::AssetDatabase& m_database;
        core::ThreadPool& m_threadPool;
        GeometryBuffers m_modelGeometry;
        GeometryBuffers m_primitiveGeometry;
        LoadedModels m_models;
        std::unordered_map<Primitive, MeshId> m_primitives;
        std::vector<Scene*> m_openScenes;
        uint64_t m_useCounter{0};
    };
} //namespace vlx::engine

#endif //VLX_ENGINE_MODEL_LOADER_HPP
