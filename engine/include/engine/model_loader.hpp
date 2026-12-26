#ifndef VLX_ENGINE_MODEL_LOADER_HPP
#define VLX_ENGINE_MODEL_LOADER_HPP

#include "engine/asset_store.hpp"
#include "engine/assets/asset_database.hpp"
#include "engine/assets/asset_meta.hpp"
#include "engine/assets/model_data.hpp"
#include "engine/geometry_buffer.hpp"
#include "engine/load_progress.hpp"

#include "vellumix/core/thread_pool.hpp"
#include "vellumix/gpu/device.hpp"
#include "vellumix/math/aabb.hpp"

#include <cstdint>
#include <deque>
#include <filesystem>
#include <functional>
#include <future>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace vlx::engine
{
    class ModelTextures;
    class Scene;

    struct Model
    {
        std::vector<MeshId> meshes;
        std::vector<MaterialId> materials;
        std::vector<TextureId> textures;
        std::vector<assets::MeshInstance> instances;
    };

    struct ModelImport
    {
        struct MaterialGuess
        {
            std::string name;
            assets::AlphaMode alphaMode{assets::AlphaMode::Opaque};
            bool hasTexture{false};
            bool canCompress{false};
        };

        std::vector<MaterialGuess> materials;
        std::vector<std::string> meshes;
        math::AABB bounds;
        uint64_t triangleCount{0};
        bool hasPackedSpecular{false};
        assets::ImportSettings settings;
    };

    class ModelLoader
    {
    public:
        ModelLoader(gpu::Device& device, AssetStore& assets, const assets::AssetDatabase& database, core::ThreadPool& threadPool);
        ~ModelLoader();
        ModelLoader(const ModelLoader&) = delete;
        ModelLoader& operator=(const ModelLoader&) = delete;

        const Model* load(const std::filesystem::path& path);
        const Model* load(assets::AssetId id);
        std::vector<const Model*> load(std::span<const assets::AssetId> ids);
        MeshId loadPrimitive(Primitive primitive);

        std::optional<ModelImport> readImport(const std::filesystem::path& path);
        bool changeSettings(const std::filesystem::path& path, const assets::ImportSettings& settings);

        void update();
        bool isLoading() const;
        bool hasMissingTextures() const;
        void finishLoading();

        void setOpenScenes(std::vector<Scene*> scenes);
        void freeUnused();
        void unloadAll();

        void removeOutdatedImports();

        MeshId findMesh(const Model& model, std::string_view name) const;

        LoadProgressCallback onProgress;

    private:
        struct LoadedModel
        {
            Model model;
            std::unique_ptr<ModelTextures> textures;
            bool hasRoom{true};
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

        std::vector<std::vector<uint32_t>> findSharedCorners(const assets::ModelData& model);
        std::vector<std::future<PreparedMesh>> prepareMeshes(assets::ModelData& model);
        std::vector<assets::MeshData> collectMeshes(std::vector<std::future<PreparedMesh>> preparing, const std::filesystem::path& path, const assets::ImportSettings& settings, const std::function<void(float)>& onCollected) const;

        void startProgress(LoadProgress::Phase phase);
        void reportStep(std::string step, float modelFraction);
        void reportModel(float fraction);
        void reportTextures();
        void report(float fraction);

        const Model* loadFile(const std::filesystem::path& path);
        bool upload(const std::filesystem::path& path, LoadedModel& out);
        std::optional<uint64_t> loadNextTexture(bool wait);
        bool uploadMeshes(std::span<const assets::MeshData> meshes, std::span<const MaterialId> materials, GeometryBuffers& buffers, std::vector<Mesh>& out);
        std::optional<GeometryPlace> findPlace(const assets::MeshData& mesh, const GeometrySize& waiting, GeometryBuffers& buffers);

        bool fitsInMemory(uint64_t bytes) const;
        void warnIfFull() const;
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
        std::deque<std::filesystem::path> m_loading;
        std::unordered_map<Primitive, MeshId> m_primitives;
        std::vector<Scene*> m_openScenes;
        uint64_t m_useCounter{0};

        LoadProgress m_progress;
        float m_modelStart{0.0f};
        float m_modelShare{1.0f};
        uint64_t m_finishedTextureBytes{0};
    };
} //namespace vlx::engine

#endif //VLX_ENGINE_MODEL_LOADER_HPP
