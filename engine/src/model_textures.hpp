#ifndef VLX_ENGINE_MODEL_TEXTURES_HPP
#define VLX_ENGINE_MODEL_TEXTURES_HPP

#include "engine/asset_store.hpp"
#include "engine/assets/asset_database.hpp"
#include "engine/assets/asset_meta.hpp"
#include "engine/assets/asset_reference.hpp"
#include "engine/assets/material_data.hpp"
#include "engine/assets/material_file.hpp"
#include "engine/assets/model_data.hpp"
#include "engine/assets/texture_data.hpp"
#include "engine/assets/texture_import.hpp"

#include "assets/imported_texture.hpp"
#include "assets/texture_cache.hpp"
#include "assets/texture_source.hpp"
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
#include <functional>
#include <future>
#include <memory>
#include <optional>
#include <unordered_map>
#include <vector>

namespace vlx::engine
{
    struct Model;

    class ModelTextures
    {
    public:
        struct UsedMaterial
        {
            assets::MaterialData data;
            assets::MaterialSettings settings;
            assets::AssetId source;
            uint32_t orm{assets::MaterialData::k_noTexture};
            float occlusion{1.0f};
            bool hasFile{false};
        };

        ModelTextures(gpu::Device& device, AssetStore& assets, core::ThreadPool& threadPool, const assets::AssetDatabase& database, const assets::ModelData& source, const assets::ImportSettings& settings, const assets::MaterialFiles& files, bool savesCombined = true);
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
        const std::vector<UsedMaterial>& getMaterials() const;
        const std::vector<assets::TextureRef>& getSources() const;
        assets::AlphaMode guessAlphaMode(const assets::MaterialData& material) const;

    private:
        using Clock = std::chrono::steady_clock;

        struct SmallVersion
        {
            assets::TextureData data;
            std::unique_ptr<gpu::TextureMemory> memory;
            uint64_t sourceBytes{0};
        };

        struct ReadTexture
        {
            std::optional<assets::ImportedTexture> imported;
            std::unique_ptr<gpu::TextureMemory> memory;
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
            uint64_t look{0};
        };

        using Channels = std::array<uint32_t, 3>;

        static SmallVersion readSmallVersion(const assets::TextureCache& cache, const assets::TextureSource& source, const assets::TextureImport& settings);

        bool uploadParts(TakenTexture& taken, const assets::TextureData& data, LoadBudget& budget);
        void restartCounting();
        bool changesWith(size_t index, uint32_t maximumSize) const;

        assets::TextureSource getSource(size_t index) const;
        uint32_t findOrm(const assets::MaterialData& material);
        uint32_t combine(const Channels& channels);

        using TextureSearch = std::function<uint32_t(const std::optional<assets::AssetReference>&, bool srgb)>;

        static void applyFile(const assets::MaterialFile& file, const TextureSearch& findTexture, UsedMaterial& material);
        assets::AssetId findSource(const std::optional<assets::AssetReference>& file) const;
        std::vector<std::optional<assets::TextureImport>> findImports() const;
        bool isAllRead() const;
        bool isMissing(uint32_t texture, const Model& model) const;
        Material makeMaterial(const UsedMaterial& used, const Model& model) const;

        gpu::Device& m_device;
        AssetStore& m_assets;
        core::ThreadPool& m_threadPool;
        const assets::AssetDatabase& m_database;
        assets::TextureCache m_cache;

        const bool m_savesCombined{true};

        std::vector<assets::TextureRef> m_sources;
        std::unordered_map<size_t, Channels> m_combined;
        const std::vector<assets::MaterialData> m_originalMaterials;
        std::vector<UsedMaterial> m_materials;
        assets::SpecularPacking m_specularPacking{assets::SpecularPacking::OcclusionRoughnessMetal};
        std::vector<std::optional<assets::TextureImport>> m_imports;
        uint32_t m_maximumSize{assets::k_fullSize};

        std::vector<std::future<SmallVersion>> m_smallVersions;
        size_t m_nextSmallVersion{0};
        std::vector<uint64_t> m_sourceBytes;
        std::deque<size_t> m_waiting;
        std::deque<ReadingTexture> m_reading;
        std::optional<TakenTexture> m_taken;
        std::vector<ArrivedTexture> m_arrived;
        std::vector<bool> m_finished;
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
