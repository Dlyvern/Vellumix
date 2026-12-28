#ifndef VLX_ENGINE_MODEL_IMPORTER_HPP
#define VLX_ENGINE_MODEL_IMPORTER_HPP

#include "engine/assets/asset_database.hpp"
#include "engine/assets/asset_id.hpp"
#include "engine/assets/model_data.hpp"
#include "engine/model_import.hpp"

#include "vellumix/core/thread_pool.hpp"

#include <atomic>
#include <cstddef>
#include <filesystem>
#include <future>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace vlx::engine
{
    class ModelReader;

    class ModelImporter
    {
    public:
        enum class State
        {
            Reading,
            ReadFailed,
            Ready,
            Copying,
            CopyFailed,
            Finished
        };

        ModelImporter(core::ThreadPool& threadPool, const assets::AssetDatabase& database, std::filesystem::path source);
        ~ModelImporter();
        ModelImporter(const ModelImporter&) = delete;
        ModelImporter& operator=(const ModelImporter&) = delete;

        void update();
        void copyInto(const std::filesystem::path& folder);
        void cancel();
        bool isBusy() const;

        State getState() const;
        std::string getStep() const;
        float getFraction() const;
        bool isInProject() const;
        const ModelImport& getImport() const;
        const std::filesystem::path& getModelPath() const;

    private:
        bool read();
        void describeMeshes();
        void describeMaterials();
        static bool isFile(const std::filesystem::path& path);
        static bool hasAlpha(const assets::TextureRef& texture);

        bool copyFiles(const std::filesystem::path& folder);
        std::optional<std::vector<std::filesystem::path>> copyTextures(const std::filesystem::path& folder);
        bool copyModel(assets::AssetId id);
        void saveInCache(assets::AssetId id) const;
        bool needsCopy(const assets::TextureRef& texture) const;

        static std::filesystem::path findFreeFolder(const std::filesystem::path& wanted);
        bool createFolder(const std::filesystem::path& folder);
        bool copyFile(const std::filesystem::path& from, const std::filesystem::path& to);
        bool writeFile(const std::vector<std::byte>& bytes, const std::filesystem::path& to);
        void removeCopies();

        const std::filesystem::path m_source;
        const std::filesystem::path m_root;
        const std::filesystem::path m_cacheDirectory;
        const std::optional<assets::AssetId> m_id;

        State m_state{State::Reading};
        ModelImport m_import;
        assets::ModelData m_model;
        std::filesystem::path m_modelPath;
        std::vector<std::filesystem::path> m_copies;

        std::atomic<bool> m_cancelled{false};
        std::atomic<float> m_copiedShare{0.0f};
        std::unique_ptr<ModelReader> m_reader;
        std::future<bool> m_work;
    };
} //namespace vlx::engine

#endif //VLX_ENGINE_MODEL_IMPORTER_HPP
