#ifndef VLX_ENGINE_MODEL_LOADER_HPP
#define VLX_ENGINE_MODEL_LOADER_HPP

#include "engine/asset_store.hpp"
#include "engine/assets/asset_database.hpp"
#include "engine/assets/asset_meta.hpp"
#include "engine/assets/asset_reference.hpp"
#include "engine/assets/model_data.hpp"
#include "engine/assets/texture_import.hpp"
#include "engine/components/decal.hpp"
#include "engine/components/missing_mesh.hpp"
#include "engine/components/own_materials.hpp"
#include "engine/detail_level.hpp"
#include "engine/far_world.hpp"
#include "engine/geometry_buffer.hpp"
#include "engine/load_progress.hpp"
#include "engine/model_import.hpp"
#include "engine/scene.hpp"
#include "engine/streaming/file_streamer.hpp"
#include "engine/texture_needs.hpp"
#include "engine/texture_streaming.hpp"

#include "vellumix/core/thread_pool.hpp"
#include "vellumix/gpu/device.hpp"

#include <chrono>
#include <cstdint>
#include <deque>
#include <filesystem>
#include <functional>
#include <future>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace vlx::engine
{
    class FarMaterials;
    class GamePack;
    class LoadBudget;
    class ModelImporter;
    class ModelReader;
    class ModelTextures;
    class PackFile;
    class StreamedTextures;
    class TerrainMeshes;
    struct PlayedModels;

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
        using AddedCallback = std::function<void(Entity)>;

        ModelLoader(gpu::Device& device, AssetStore& assets, const assets::AssetDatabase& database, FileStreamer& streamer, core::ThreadPool& threadPool);
        ModelLoader(gpu::Device& device, AssetStore& assets, const GamePack& pack, FileStreamer& streamer, core::ThreadPool& threadPool);
        ~ModelLoader();
        ModelLoader(const ModelLoader&) = delete;
        ModelLoader& operator=(const ModelLoader&) = delete;

        const Model* load(const std::filesystem::path& path);
        void loadInBackground(const std::filesystem::path& path);
        void loadInBackground(std::span<const assets::AssetId> ids);
        void loadFor(std::span<const Entity> entities);
        bool isLoadingFor(Entity entity) const;
        void keepLoaded(std::vector<assets::AssetId> files);
        bool isLoadingKept() const;
        PlayedModels makePlayedModels();
        void addToScene(Scene& scene, const std::filesystem::path& path, AddedCallback onAdded = {});
        MeshId loadPrimitive(Primitive primitive);

        std::unique_ptr<ModelImporter> startImport(const std::filesystem::path& path) const;
        std::optional<ModelImport> readImport(const std::filesystem::path& path);
        bool unpackMaterials(const std::filesystem::path& path, const std::filesystem::path& folder, assets::ImportSettings& settings);
        bool changeSettings(const std::filesystem::path& path, const assets::ImportSettings& settings);
        void reloadTexture(const std::filesystem::path& texture);
        std::optional<assets::TextureImport> findTextureImport(const std::filesystem::path& texture) const;
        TextureId findTexture(const std::filesystem::path& texture) const;
        uint32_t getLoadedSide(TextureId texture) const;
        uint64_t findMeshBytes(assets::AssetId model) const;
        void reloadMaterial(const std::filesystem::path& material);
        void setTextureQuality(DetailLevel quality);
        void setTextureStreaming(const TextureStreamingSettings& settings);

        void update(const TextureNeeds& needs);
        bool isLoading() const;
        bool isLoadingModels() const;
        void sharpenTextures();
        bool isSharpening() const;
        const TextureStreamingStats& getTextureStreamingStats() const;
        const LoadProgress& getProgress() const;
        std::unordered_map<std::filesystem::path, float> getLoadingModels() const;
        bool hasMissingTextures() const;
        void finishModels();
        void finishLoading();
        void finishAdding();
        void cancelLoading();

        void setOpenScenes(std::vector<Scene*> scenes);
        void freeUnused();
        void unloadAll();

        FarWorld& getFarWorld();

        void removeOutdatedImports();

        LoadProgressCallback onProgress;
        std::function<void(const std::filesystem::path&)> onFailed;

    private:
        static constexpr GeometrySize k_smallestBuffer{.vertices = 64 * 1024, .indexWords = 128 * 1024, .groups = 2 * 1024};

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
            uint64_t meshBytes{0};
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
            GeometrySize smallestBuffer{k_smallestBuffer};
            std::shared_ptr<GeometryBuffer> buffer;
            std::future<GeometryMemory> memory;
            std::optional<GeometryRange> range;
            uint64_t writtenBytes{0};
        };

        struct FarUpload
        {
            FarWorld::Finished finished;
            MeshUpload upload;
        };

        struct NewObjects
        {
            Scene* scene{nullptr};
            std::filesystem::path model;
            AddedCallback onAdded;
            Entity root;
            size_t addedCount{0};
        };

        struct MeshPlace
        {
            Entity entity;
            MeshId mesh;
        };

        struct LeavingModel
        {
            std::vector<MeshId> meshes;
            uint64_t meshBytes{0};
        };

        struct UsedAssets
        {
            std::unordered_set<uint32_t> meshes;
            std::unordered_set<uint32_t> materials;
            std::unordered_set<assets::AssetId> sources;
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
        void reportSharpening();
        void report(float fraction);

        bool isLoading(assets::AssetId source) const;
        LoadingModels::iterator findLoading(const std::filesystem::path& key);
        const LoadedModel* findLoaded(assets::AssetId id) const;
        LoadingModel& request(const std::filesystem::path& key);
        void startReading();
        void startReading(LoadingModel& loading);

        void loadModels(LoadBudget& budget);
        LoadState advance(LoadingModel& loading, LoadBudget& budget);
        void prepareUpload(LoadingModel& loading, bool waits);
        void addMesh(LoadingModel& loading, const assets::PackedMesh& packed);
        void complete(LoadingModel& loading, LoadState state);
        void addLoaded(LoadingModel& loading);
        static void logMeshes(const LoadingModel& loading);

        void reloadTextures(const std::filesystem::path& path, LoadedModel& loaded);
        void readMissingTextures(const std::filesystem::path& path, LoadedModel& loaded);

        bool isAdding() const;
        void addNewObjects(Clock::time_point end);
        static bool addObjects(NewObjects& objects, const Model& model, Clock::time_point end);
        void findPlaces();
        void placeMeshes(Clock::time_point end);
        void loadOwnMaterials();
        std::vector<assets::AssetReference> loadMaterials(components::OwnMaterials& materials);
        bool loadMaterial(components::Decal& decal);
        std::optional<assets::AssetReference> loadMaterial(const assets::AssetReference& file);
        const LoadedModel* findOrLoad(const components::MissingMesh& missing);
        void reportMissing(const assets::AssetReference& missing);
        void reportMissingMeshes();
        void countFrame();

        void loadNewParts(LoadBudget& budget);
        bool loadNextTexture(LoadBudget& budget);
        void streamTextures(const TextureNeeds& needs, LoadBudget& budget);
        void updateTerrain(LoadBudget& budget);
        void updateFarWorld(LoadBudget& budget);
        LoadState uploadFarMesh(LoadBudget& budget);
        GeometrySize findFarBufferSize() const;
        LoadState uploadNextMesh(const assets::PackedMesh& mesh, GeometryBuffers& buffers, MeshUpload& upload, LoadBudget& budget);
        LoadState reserveRange(const assets::PackedMesh& mesh, GeometryBuffers& buffers, MeshUpload& upload, bool waits);
        static std::optional<GeometryPlace> findPlace(const GeometrySize& mesh, const GeometrySize& waiting, GeometryBuffers& buffers);
        static GeometrySize chooseBufferSize(const GeometrySize& mesh, const MeshUpload& upload);
        bool prepareGeometry(const GeometrySize& mesh, MeshUpload& upload);
        std::shared_ptr<GeometryBuffer> createGeometry(const GeometrySize& mesh, MeshUpload& upload);

        int64_t getFreeMemory(bool rightNow = false) const;
        bool fitsInMemory(uint64_t bytes, bool rightNow = false) const;
        void warnIfFull() const;
        bool makeRoom(uint64_t bytes, bool waits = false);
        UsedAssets findUsedAssets() const;
        LoadedModels::iterator findOldestUnused(const UsedAssets& used);
        void removeLater(Model& model, uint64_t meshBytes);
        void removeLeaving(Clock::time_point end);

        gpu::Device& m_device;
        AssetStore& m_assets;
        const assets::AssetDatabase& m_database;
        std::shared_ptr<const PackFile> m_pack;
        core::ThreadPool& m_threadPool;
        std::unique_ptr<StreamedTextures> m_streamedTextures;
        GeometryBuffers m_modelGeometry;
        GeometryBuffers m_primitiveGeometry;
        GeometryBuffers m_terrainGeometry;
        GeometryBuffers m_farGeometry;
        LoadedModels m_models;
        LoadingModels m_loadingModels;
        std::deque<std::filesystem::path> m_loadingTextures;
        std::vector<std::unique_ptr<ModelReader>> m_cancelledReaders;
        std::unordered_map<Primitive, MeshId> m_primitives;
        std::unique_ptr<TerrainMeshes> m_terrainMeshes;
        std::optional<MeshUpload> m_terrainUpload;
        std::unique_ptr<FarMaterials> m_farMaterials;
        std::unique_ptr<FarWorld> m_farWorld;
        std::optional<FarUpload> m_farUpload;
        std::vector<Scene*> m_openScenes;
        std::vector<assets::AssetId> m_keptFiles;
        std::deque<NewObjects> m_newObjects;
        std::vector<MeshPlace> m_places;
        std::unordered_set<assets::AssetId> m_failedModels;
        std::unordered_set<assets::AssetId> m_reportedAssets;
        std::deque<LeavingModel> m_leavingModels;
        uint64_t m_useCounter{0};
        DetailLevel m_textureQuality{DetailLevel::Full};

        bool m_placesMeshes{false};
        bool m_loadsOwnMaterials{false};
        bool m_reportsMissing{false};
        bool m_sharpensTextures{false};
        Clock::time_point m_lastPlaced;
        std::optional<LoadTimes> m_times;

        LoadProgress m_progress;
        uint64_t m_finishedModelBytes{0};
        uint64_t m_finishedTextureBytes{0};
    };
} //namespace vlx::engine

#endif //VLX_ENGINE_MODEL_LOADER_HPP
