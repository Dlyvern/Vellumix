#ifndef VLX_ENGINE_MODEL_TEXTURES_HPP
#define VLX_ENGINE_MODEL_TEXTURES_HPP

#include "engine/asset_store.hpp"
#include "engine/assets/asset_database.hpp"
#include "engine/assets/asset_meta.hpp"
#include "engine/assets/material_data.hpp"
#include "engine/assets/material_file.hpp"
#include "engine/assets/model_data.hpp"
#include "engine/assets/texture_data.hpp"
#include "engine/assets/texture_import.hpp"

#include "assets/imported_texture.hpp"
#include "assets/texture_cache.hpp"
#include "assets/texture_file.hpp"
#include "assets/texture_source.hpp"
#include "load_budget.hpp"
#include "material_textures.hpp"

#include "vellumix/core/thread_pool.hpp"
#include "vellumix/gpu/device.hpp"
#include "vellumix/gpu/texture.hpp"
#include "vellumix/gpu/texture_tiling.hpp"

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <filesystem>
#include <future>
#include <memory>
#include <optional>
#include <vector>

namespace vlx::engine
{
    class StreamedTextures;
    struct Model;

    class ModelTextures
    {
    public:
        using BoxValue = MaterialTextures::BoxValue;
        using UsedMaterial = MaterialTextures::UsedMaterial;

        ModelTextures(gpu::Device& device, AssetStore& assets, core::ThreadPool& threadPool, const assets::AssetDatabase& database, MaterialTextures materialTextures, StreamedTextures* streamedTextures);
        ModelTextures(const ModelTextures&) = delete;
        ModelTextures& operator=(const ModelTextures&) = delete;

        bool addSmallVersions(Model& model, LoadBudget& budget);
        void setMaterials(const assets::ImportSettings& settings, const assets::MaterialFiles& files);
        void applyTo(Model& model);
        void setMaximumSize(uint32_t size);

        void startReading();
        std::optional<uint64_t> takeNext(bool wait);
        bool hasTaken() const;
        void uploadTaken(LoadBudget& budget);
        void showArrived(Model& model);

        bool isComplete() const;
        bool hasMissing(const Model& model) const;
        uint64_t getTotalBytes() const;
        uint64_t getReadBytes() const;
        void logResult(const std::filesystem::path& path) const;

        bool uses(const std::filesystem::path& texture) const;
        std::optional<assets::TextureImport> findImport(const std::filesystem::path& texture) const;
        TextureId findTexture(const std::filesystem::path& texture, const Model& model) const;
        const std::vector<UsedMaterial>& getMaterials() const;
        const std::vector<assets::TextureRef>& getSources() const;
        assets::AlphaMode guessAlphaMode(const assets::MaterialData& material) const;

    private:
        using Clock = std::chrono::steady_clock;

        struct SmallVersion
        {
            assets::TextureData data;
            std::unique_ptr<gpu::TextureMemory> memory;
            std::optional<assets::TextureFile> file;
            uint64_t sourceBytes{0};
        };

        struct ReadTexture
        {
            std::optional<assets::ImportedTexture> imported;
            std::unique_ptr<gpu::TextureMemory> memory;
            std::optional<assets::TextureFile> file;
        };

        struct ReadingTexture
        {
            size_t index{0};
            std::future<ReadTexture> texture;
        };

        struct TakenTexture
        {
            size_t index{0};
            ReadTexture read;
            std::unique_ptr<gpu::Texture> texture;
        };

        struct ArrivedTexture
        {
            size_t index{0};
            std::unique_ptr<gpu::Texture> texture;
            std::optional<assets::TextureFile> file;
            uint64_t look{0};
        };

        static SmallVersion readSmallVersion(const assets::TextureCache& cache, const assets::TextureSource& source, const assets::TextureImport& settings);
        static std::optional<assets::TextureFile> findFile(const assets::TextureCache& cache, const assets::TextureSource& source, const assets::TextureImport& settings);

        bool alwaysStreams() const;
        bool isStreaming() const;
        bool startsSmall(size_t index) const;
        void stream(size_t index, TextureId texture, assets::TextureFile file);

        bool uploadParts(TakenTexture& taken, const assets::TextureData& data, LoadBudget& budget);
        void restartCounting();
        bool changesWith(size_t index, uint32_t maximumSize) const;

        void resizeLists();
        std::optional<size_t> findIndex(const std::filesystem::path& texture) const;
        static bool usesTexture(const UsedMaterial& material, const std::vector<bool>& textures);
        std::vector<gpu::TextureTiling> findTilings() const;
        bool isAllRead() const;
        bool isMissing(uint32_t texture, const Model& model) const;
        Material makeMaterial(const UsedMaterial& used, const Model& model) const;

        gpu::Device& m_device;
        AssetStore& m_assets;
        core::ThreadPool& m_threadPool;
        const assets::AssetDatabase& m_database;
        assets::TextureCache m_cache;

        StreamedTextures* m_streamedTextures{nullptr};

        MaterialTextures m_materialTextures;
        std::vector<std::optional<assets::TextureImport>> m_imports;
        std::vector<gpu::TextureTiling> m_tilings;
        uint32_t m_maximumSize{assets::k_fullSize};

        std::vector<std::future<SmallVersion>> m_smallVersions;
        size_t m_nextSmallVersion{0};
        std::vector<uint64_t> m_sourceBytes;
        std::deque<size_t> m_waiting;
        std::deque<ReadingTexture> m_reading;
        std::optional<TakenTexture> m_taken;
        std::vector<ArrivedTexture> m_arrived;
        std::vector<bool> m_finished;
        std::vector<bool> m_streamed;
        std::vector<bool> m_hasAlpha;
        std::vector<uint32_t> m_longerSides;

        Clock::time_point m_start;
        Clock::time_point m_lastShown;
        size_t m_loadedCount{0};
        size_t m_cachedCount{0};
        uint64_t m_loadedBytes{0};
        uint64_t m_totalBytes{0};
        uint64_t m_readBytes{0};
    };
} //namespace vlx::engine

#endif //VLX_ENGINE_MODEL_TEXTURES_HPP
