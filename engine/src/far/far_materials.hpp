#ifndef VLX_ENGINE_FAR_MATERIALS_HPP
#define VLX_ENGINE_FAR_MATERIALS_HPP

#include "far/far_object.hpp"
#include "load_budget.hpp"

#include "engine/asset_store.hpp"
#include "engine/assets/asset_database.hpp"

#include "vellumix/core/thread_pool.hpp"
#include "vellumix/gpu/device.hpp"

#include <cstdint>
#include <filesystem>
#include <memory>
#include <optional>
#include <unordered_map>
#include <vector>

namespace vlx::engine
{
    class ModelReader;
    class PackFile;
    class StreamedTextures;

    class FarMaterials
    {
    public:
        FarMaterials(gpu::Device& device, AssetStore& assets, const assets::AssetDatabase& database, core::ThreadPool& threadPool, StreamedTextures& streamedTextures);
        ~FarMaterials();
        FarMaterials(const FarMaterials&) = delete;
        FarMaterials& operator=(const FarMaterials&) = delete;

        void setPack(std::shared_ptr<const PackFile> pack);

        std::optional<std::vector<MaterialId>> find(const std::vector<FarMaterial>& materials);
        void update(LoadBudget& budget, bool loadsTextures);
        void clear();

        void reloadModel(const std::filesystem::path& model);
        void reloadMaterial(const std::filesystem::path& material);
        void reloadTexture(const std::filesystem::path& texture);
        void setMaximumSize(uint32_t size);

    private:
        enum class State
        {
            Waiting,
            Reading,
            Uploading,
            Ready,
            Failed
        };

        struct Source;

        const Source* request(assets::AssetId id);
        std::optional<MaterialId> find(const FarMaterial& material);
        MaterialId getPrimitiveMaterial();

        void startReading();
        void finishReading(const std::filesystem::path& path, Source& source);
        void loadNextTexture(Source& source, LoadBudget& budget);
        void applySettings(const std::filesystem::path& path, Source& source);

        gpu::Device& m_device;
        AssetStore& m_assets;
        const assets::AssetDatabase& m_database;
        std::shared_ptr<const PackFile> m_pack;
        core::ThreadPool& m_threadPool;
        StreamedTextures& m_streamedTextures;

        std::unordered_map<std::filesystem::path, std::unique_ptr<Source>> m_sources;
        std::vector<std::unique_ptr<ModelReader>> m_cancelledReaders;
        MaterialId m_primitiveMaterial;
        uint32_t m_maximumSize{UINT32_MAX};
    };
} //namespace vlx::engine

#endif //VLX_ENGINE_FAR_MATERIALS_HPP
