#ifndef VLX_ENGINE_MODEL_READER_HPP
#define VLX_ENGINE_MODEL_READER_HPP

#include "engine/assets/asset_id.hpp"
#include "engine/assets/asset_meta.hpp"
#include "engine/assets/material_file.hpp"
#include "engine/assets/model_data.hpp"

#include "assets/model_cache.hpp"
#include "material_textures.hpp"

#include "vellumix/core/thread_pool.hpp"

#include <atomic>
#include <chrono>
#include <cstdint>
#include <filesystem>
#include <future>
#include <memory>
#include <optional>
#include <vector>

namespace vlx::engine
{
    class PackFile;

    class ModelReader
    {
    public:
        enum class Step
        {
            Loading,
            Importing,
            MakingLevels
        };

        struct Source
        {
            std::filesystem::path path;
            assets::AssetId id;
            std::filesystem::path cacheDirectory;
            assets::MaterialPaths materials;
            std::shared_ptr<const PackFile> pack;
            bool onlyMaterials{false};
        };

        struct Packed
        {
            assets::ImportSettings settings;
            MaterialTextures::ReadyMaterials materials;
        };

        struct Result
        {
            assets::ModelData model;
            std::optional<Packed> packed;
            assets::MaterialFiles materials;
            std::optional<assets::ModelCacheKey> cacheKey;
            bool cached{false};
            double levelMs{0.0};
        };

        ModelReader(core::ThreadPool& threadPool, Source source);
        ~ModelReader();
        ModelReader(const ModelReader&) = delete;
        ModelReader& operator=(const ModelReader&) = delete;

        void cancel();
        bool waitFor(std::chrono::milliseconds time) const;
        std::optional<Result> take();

        Step getStep() const;
        float getFraction() const;

    private:
        struct PreparedMesh
        {
            assets::PackedMesh mesh;
            float keptSurface{1.0f};
        };

        template<typename T>
        static void makeNamesUnique(std::vector<T>& items);

        std::optional<Result> read();
        std::optional<Result> readPacked() const;
        std::vector<std::vector<uint32_t>> findSharedCorners(const assets::ModelData& model);
        std::vector<std::future<PreparedMesh>> prepareMeshes(assets::ModelData& model);
        std::vector<assets::PackedMesh> collectMeshes(std::vector<std::future<PreparedMesh>> preparing);

        core::ThreadPool& m_threadPool;
        const Source m_source;
        std::atomic<bool> m_cancelled{false};
        std::atomic<Step> m_step{Step::Loading};
        std::atomic<float> m_fraction{0.0f};
        std::future<std::optional<Result>> m_result;
    };
} //namespace vlx::engine

#endif //VLX_ENGINE_MODEL_READER_HPP
