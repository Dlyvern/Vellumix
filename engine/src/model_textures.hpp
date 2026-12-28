#ifndef VLX_ENGINE_MODEL_TEXTURES_HPP
#define VLX_ENGINE_MODEL_TEXTURES_HPP

#include "engine/asset_store.hpp"
#include "engine/assets/asset_meta.hpp"
#include "engine/assets/material_data.hpp"
#include "engine/assets/model_data.hpp"
#include "engine/assets/texture_data.hpp"

#include "assets/texture_cache.hpp"
#include "assets/texture_compressor.hpp"
#include "load_budget.hpp"

#include "vellumix/core/thread_pool.hpp"
#include "vellumix/gpu/device.hpp"
#include "vellumix/gpu/texture.hpp"

#include <array>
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
    struct Model;

    class ModelTextures
    {
    public:
        ModelTextures(gpu::Device& device, AssetStore& assets, core::ThreadPool& threadPool, const assets::TextureCache& cache, const assets::ModelData& source, const assets::ImportSettings& settings);
        ModelTextures(const ModelTextures&) = delete;
        ModelTextures& operator=(const ModelTextures&) = delete;

        bool addSmallVersions(Model& model, LoadBudget& budget);
        void changeSettings(const assets::ImportSettings& settings, Model& model);

        void startReading();
        std::optional<uint64_t> takeNext(bool wait);
        void uploadTaken();
        void showArrived(Model& model);

        bool isComplete() const;
        bool hasMissing(const Model& model) const;
        uint64_t getTotalBytes() const;
        uint64_t getReadBytes() const;
        void logResult(const std::filesystem::path& path) const;

        const std::vector<assets::MaterialData>& getMaterials() const;
        assets::AlphaMode guessAlphaMode(const assets::MaterialData& material) const;
        bool canCompress(const assets::MaterialData& material) const;
        bool hasPackedSpecular() const;

    private:
        using Clock = std::chrono::steady_clock;

        struct SmallVersion
        {
            assets::TextureData data;
            uint64_t sourceBytes{0};
        };

        struct ImportedTexture
        {
            assets::TextureData data;
            bool cached{false};
        };

        struct ReadingTexture
        {
            size_t index{0};
            std::future<std::optional<ImportedTexture>> texture;
        };

        struct TakenTexture
        {
            size_t index{0};
            std::optional<ImportedTexture> texture;
        };

        struct ArrivedTexture
        {
            size_t index{0};
            std::unique_ptr<gpu::Texture> texture;
        };

        static bool canUseSpecular(const assets::MaterialData& material);
        static SmallVersion readSmallVersion(const assets::TextureCache& cache, const std::filesystem::path& path, const assets::TextureImport& settings);
        static std::optional<ImportedTexture> importTexture(const assets::TextureCache& cache, const std::filesystem::path& path, const assets::TextureImport& settings);

        uint32_t findOrmTexture(const assets::MaterialData& material) const;
        std::array<uint32_t, 4> getTextures(const assets::MaterialData& material) const;
        std::vector<std::optional<assets::TextureImport>> findImports() const;
        bool isAllRead() const;
        bool isMissing(uint32_t texture, const Model& model) const;
        Material makeMaterial(const assets::MaterialData& data, const Model& model) const;

        gpu::Device& m_device;
        AssetStore& m_assets;
        core::ThreadPool& m_threadPool;
        assets::TextureCache m_cache;

        std::vector<assets::TextureRef> m_sources;
        std::vector<assets::MaterialData> m_materials;
        assets::ImportSettings m_settings;
        std::vector<std::optional<assets::TextureImport>> m_imports;

        std::vector<std::future<SmallVersion>> m_smallVersions;
        size_t m_nextSmallVersion{0};
        std::vector<uint64_t> m_sourceBytes;
        std::deque<size_t> m_waiting;
        std::deque<ReadingTexture> m_reading;
        std::optional<TakenTexture> m_taken;
        std::vector<ArrivedTexture> m_arrived;
        std::vector<bool> m_finished;
        std::vector<bool> m_hasAlpha;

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
