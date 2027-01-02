#ifndef VLX_ENGINE_FAR_VERSIONS_HPP
#define VLX_ENGINE_FAR_VERSIONS_HPP

#include "engine/assets/asset_id.hpp"
#include "engine/cell_place.hpp"

#include "vellumix/core/thread_pool.hpp"

#include <atomic>
#include <cstddef>
#include <filesystem>
#include <future>
#include <mutex>
#include <unordered_map>
#include <vector>

namespace vlx::engine
{
    namespace assets
    {
        class AssetDatabase;
    }

    struct CellInfo;
    struct FarVersion;

    class FarVersions
    {
    public:
        struct Job
        {
            std::filesystem::path scene;
            assets::AssetId id;
            std::filesystem::path cacheDirectory;
            std::unordered_map<assets::AssetId, std::filesystem::path> models;

            void addModels(const CellInfo& cell, const assets::AssetDatabase& database);
        };

        struct Progress
        {
            size_t madeCount{0};
            size_t count{0};
        };

        explicit FarVersions(core::ThreadPool& threadPool);
        ~FarVersions();
        FarVersions(const FarVersions&) = delete;
        FarVersions& operator=(const FarVersions&) = delete;

        void start(Job job);
        void cancel();
        void finish();

        bool isBusy() const;
        Progress getProgress() const;
        std::vector<CellPlace> takeMade();

    private:
        struct Work;

        void run(const Job& job);
        bool readScene(Work& work);
        void findOutdated(Work& work) const;
        void makeVersions(Work& work);
        void loadModel(Work& work, assets::AssetId id);
        void save(const Work& work, const CellPlace& place, const FarVersion& version);

        core::ThreadPool& m_threadPool;
        std::atomic<bool> m_cancelled{false};
        std::atomic<size_t> m_madeCount{0};
        std::atomic<size_t> m_count{0};
        std::mutex m_reading;
        std::mutex m_finishing;
        std::vector<CellPlace> m_made;
        std::future<void> m_running;
    };
} //namespace vlx::engine

#endif //VLX_ENGINE_FAR_VERSIONS_HPP
