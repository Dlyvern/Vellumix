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

#include <chrono>
#include <cstdint>
#include <deque>
#include <filesystem>
#include <functional>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <unordered_map>
#include <vector>

namespace vlx::engine
{
    class LoadBudget;
    class ModelReader;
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
        using LoadedCallback = std::function<void(const Model&)>;

        ModelLoader(gpu::Device& device, AssetStore& assets, const assets::AssetDatabase& database, core::ThreadPool& threadPool);
        ~ModelLoader();
        ModelLoader(const ModelLoader&) = delete;
        ModelLoader& operator=(const ModelLoader&) = delete;

        const Model* load(const std::filesystem::path& path);
        void loadInBackground(const std::filesystem::path& path, LoadedCallback onLoaded = {});
        void loadInBackground(std::span<const assets::AssetId> ids);
        MeshId loadPrimitive(Primitive primitive);

        std::optional<ModelImport> readImport(const std::filesystem::path& path);
        bool changeSettings(const std::filesystem::path& path, const assets::ImportSettings& settings);

        void update();
        bool isLoading() const;
        bool hasMissingTextures() const;
        void finishModels();
        void finishLoading();
        void cancelLoading();

        void setOpenScenes(std::vector<Scene*> scenes);
        void freeUnused();
        void unloadAll();

        void removeOutdatedImports();

        LoadProgressCallback onProgress;

    private:
        enum class LoadState
        {
            Waiting,
            Loaded,
            Failed
        };

        struct LoadingModel;

        struct LoadedModel
        {
            Model model;
            std::unordered_map<std::string, MeshId> meshesByName;
            std::unique_ptr<ModelTextures> textures;
            bool hasRoom{true};
            uint64_t lastUse{0};
        };

        struct GeometryPlace
        {
            std::shared_ptr<GeometryBuffer> buffer;
            GeometryRange range;
        };

        struct MeshUpload
        {
            GeometrySize waiting;
            std::shared_ptr<GeometryBuffer> buffer;
            std::vector<Mesh> meshes;
        };

        using Clock = std::chrono::steady_clock;
        using LoadedModels = std::unordered_map<std::filesystem::path, LoadedModel>;
        using LoadingModels = std::deque<std::unique_ptr<LoadingModel>>;
        using GeometryBuffers = std::vector<std::weak_ptr<GeometryBuffer>>;

        struct LoadTimes
        {
            Clock::time_point start;
            Clock::time_point lastFrame;
            Clock::duration longestFrame{0};
            uint32_t frameCount{0};
        };

        void setPhase(LoadProgress::Phase phase);
        void reportModels();
        void reportTextures();
        void report(float fraction);

        LoadingModels::iterator findLoading(const std::filesystem::path& key);
        const LoadedModel* findLoaded(assets::AssetId id) const;
        LoadingModel& request(const std::filesystem::path& key);
        void startReading();
        void startReading(LoadingModel& loading);

        void loadModels(LoadBudget& budget);
        LoadState advance(LoadingModel& loading, LoadBudget& budget);
        void prepareUpload(LoadingModel& loading);
        void complete(LoadingModel& loading, LoadState state);
        void addLoaded(LoadingModel& loading);

        void placeMeshes();
        void reportMissingMeshes();
        void countFrame();

        std::optional<uint64_t> loadNextTexture(bool wait);
        bool uploadNextMesh(const assets::PackedMesh& mesh, std::span<const MaterialId> materials, GeometryBuffers& buffers, MeshUpload& upload);
        std::optional<GeometryPlace> findPlace(const assets::PackedMesh& mesh, const GeometrySize& waiting, GeometryBuffers& buffers);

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
        LoadingModels m_loadingModels;
        std::deque<std::filesystem::path> m_loadingTextures;
        std::vector<std::unique_ptr<ModelReader>> m_cancelledReaders;
        std::unordered_map<Primitive, MeshId> m_primitives;
        std::vector<Scene*> m_openScenes;
        uint64_t m_useCounter{0};

        bool m_placesMeshes{false};
        bool m_reportsMissing{false};
        Clock::time_point m_lastPlaced;
        std::optional<LoadTimes> m_times;

        LoadProgress m_progress;
        uint64_t m_finishedModelBytes{0};
        uint64_t m_finishedTextureBytes{0};
    };
} //namespace vlx::engine

#endif //VLX_ENGINE_MODEL_LOADER_HPP
