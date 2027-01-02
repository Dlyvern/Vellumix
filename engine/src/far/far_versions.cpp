#include "engine/far_versions.hpp"

#include "far/far_cache.hpp"
#include "far/far_maker.hpp"
#include "far/far_meshes.hpp"
#include "far/far_object.hpp"
#include "far/far_scene.hpp"

#include "assets/binary_file.hpp"
#include "assets/model_cache.hpp"
#include "model_reader.hpp"

#include "engine/assets/asset_database.hpp"
#include "engine/cell_info.hpp"
#include "engine/cell_place.hpp"

#include "vellumix/core/log.hpp"
#include "vellumix/core/path.hpp"
#include "vellumix/math/aabb.hpp"

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <exception>
#include <map>
#include <optional>
#include <thread>
#include <unordered_set>
#include <utility>
#include <vector>

namespace vlx::engine
{
    struct FarVersions::Work
    {
        struct Cell
        {
            std::vector<FarObject> objects;
            math::AABB bounds;
            uint64_t key{0};
            std::vector<CellPlace> neighbours;
            std::unordered_set<assets::AssetId> models;
        };

        struct Model
        {
            assets::ModelCacheKey key;
            FarMeshes::Scales scales;
            size_t waitingCells{0};
        };

        explicit Work(const Job& newJob) : job(newJob), cache(newJob.cacheDirectory, newJob.id)
        {

        }

        const Job& job;
        FarCache cache;
        FarMeshes meshes;
        std::map<CellPlace, Cell> cells;
        std::vector<CellPlace> outdated;
        std::unordered_map<assets::AssetId, Model> models;

        void findModels()
        {
            for(const auto& [id, path] : job.models)
            {
                if(const std::optional<assets::ModelCacheKey> key = assets::ModelCache::makeKey(id, path))
                    models.emplace(id, Model{*key, {}, 0});
            }
        }

        uint64_t makeKey(const std::vector<FarObject>& objects) const
        {
            std::vector<uint64_t> checksums;
            checksums.reserve(objects.size());

            for(const FarObject& object : objects)
            {
                const auto model = models.find(object.model);

                std::vector<std::byte> bytes;
                assets::BinaryWriter writer(bytes);
                writer.write(object.primitive);
                writer.write(object.model.value);
                writer.write(model != models.end() ? model->second.key.source : assets::FileStamp{});
                writer.writeText(object.mesh);
                writer.write(object.matrix);

                for(const auto& [name, file] : object.ownMaterials)
                {
                    writer.writeText(name);
                    writer.write(file.value);
                }

                checksums.push_back(assets::addToChecksum(0, bytes.data(), bytes.size()));
            }

            std::ranges::sort(checksums);
            return assets::addToChecksum(assets::ModelCache::getFormatVersion(), checksums.data(), checksums.size() * sizeof(uint64_t));
        }

        void addNeeds(Cell& cell, const std::vector<FarObject>& objects)
        {
            for(const FarObject& object : objects)
            {
                if(object.primitive != Primitive::None)
                {
                    meshes.addPrimitive(object.primitive, FarMeshes::findScale(object.matrix));
                    continue;
                }

                const auto model = models.find(object.model);

                if(model == models.end())
                    continue;

                model->second.scales[object.mesh].insert(FarMeshes::findScale(object.matrix));

                if(cell.models.insert(object.model).second)
                    ++model->second.waitingCells;
            }
        }
    };

    void FarVersions::Job::addModels(const CellInfo& cell, const assets::AssetDatabase& database)
    {
        for(const assets::AssetId model : cell.models)
        {
            if(const std::optional<std::filesystem::path> path = database.findPath(model))
                models.emplace(model, *path);
        }
    }

    FarVersions::FarVersions(core::ThreadPool& threadPool) : m_threadPool(threadPool)
    {

    }

    FarVersions::~FarVersions()
    {
        cancel();
    }

    void FarVersions::start(Job job)
    {
        cancel();
        finish();
        m_cancelled = false;
        m_madeCount = 0;
        m_count = 0;
        takeMade();
        m_running = std::async(std::launch::async, [this, job = std::move(job)] { run(job); });
    }

    void FarVersions::cancel()
    {
        m_cancelled = true;
        const std::lock_guard lock(m_reading);
    }

    void FarVersions::finish()
    {
        if(m_running.valid())
            m_running.get();
    }

    bool FarVersions::isBusy() const
    {
        return m_running.valid() && m_running.wait_for(std::chrono::seconds(0)) != std::future_status::ready;
    }

    FarVersions::Progress FarVersions::getProgress() const
    {
        return {m_madeCount, m_count};
    }

    std::vector<CellPlace> FarVersions::takeMade()
    {
        const std::lock_guard lock(m_finishing);
        return std::exchange(m_made, {});
    }

    void FarVersions::run(const Job& job)
    {
        try
        {
            Work work(job);
            work.findModels();

            if(!readScene(work))
                return;

            findOutdated(work);
            m_count = work.outdated.size();

            if(!work.outdated.empty())
                makeVersions(work);
        }
        catch(const std::exception& error)
        {
            VLX_WARN("The far versions of {} could not be made: {}", core::toUtf8(job.scene.filename()), error.what());
        }
    }

    bool FarVersions::readScene(Work& work)
    {
        std::optional<FarScene> scene;

        {
            const std::lock_guard lock(m_reading);

            if(m_cancelled)
                return false;

            scene.emplace(work.job.scene);
        }

        if(scene->getWorldSettings().loadEverything)
            return false;

        for(const auto& [place, info] : scene->getCells())
        {
            const std::lock_guard lock(m_reading);

            if(m_cancelled)
                return false;

            Work::Cell& cell = work.cells[place];
            cell.objects = scene->readObjects(place);
            cell.bounds = info.bounds;
            cell.key = work.makeKey(cell.objects);
        }

        work.cache.removeOthers(scene->getCells());
        return true;
    }

    void FarVersions::findOutdated(Work& work) const
    {
        constexpr float k_margin = 0.02f;

        for(auto& [place, cell] : work.cells)
        {
            if(work.cache.isCurrent(place, cell.key))
                continue;

            work.outdated.push_back(place);
            work.addNeeds(cell, cell.objects);

            const math::AABB reach{cell.bounds.min - k_margin, cell.bounds.max + k_margin};

            for(const auto& [otherPlace, other] : work.cells)
            {
                if(otherPlace == place || !math::intersects(other.bounds, reach))
                    continue;

                cell.neighbours.push_back(otherPlace);
                work.addNeeds(cell, other.objects);
            }
        }
    }

    void FarVersions::makeVersions(Work& work)
    {
        const auto start = std::chrono::steady_clock::now();
        const FarMaker maker(work.meshes);
        uint64_t bytes = 0;

        for(const CellPlace& place : work.outdated)
        {
            const Work::Cell& cell = work.cells.at(place);

            for(const assets::AssetId id : cell.models)
            {
                if(!m_cancelled && !work.meshes.hasModel(id))
                    loadModel(work, id);
            }

            std::vector<FarObject> neighbours;

            for(const CellPlace& neighbour : cell.neighbours)
            {
                const std::vector<FarObject>& objects = work.cells.at(neighbour).objects;
                neighbours.insert(neighbours.end(), objects.begin(), objects.end());
            }

            const std::optional<FarVersion> version = m_cancelled ? std::nullopt : maker.make(place, cell.objects, neighbours, m_cancelled);

            if(!version)
                return;

            save(work, place, *version);
            bytes += version->mesh.vertices.size() * sizeof(assets::PackedVertex) + version->mesh.indexWords.size() * sizeof(uint32_t);
            ++m_madeCount;

            for(const assets::AssetId id : cell.models)
            {
                if(--work.models.at(id).waitingCells == 0)
                    work.meshes.removeModel(id);
            }
        }

        VLX_INFO("Made the far versions of {} of {} cells in {:.1f} s: {:.1f} MB", m_madeCount.load(), work.cells.size(), std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count(), static_cast<double>(bytes) / (1024.0 * 1024.0));
    }

    void FarVersions::save(const Work& work, const CellPlace& place, const FarVersion& version)
    {
        constexpr int k_tries = 10;
        constexpr std::chrono::milliseconds k_pause{20};

        for(int i = 0; i < k_tries; ++i)
        {
            if(work.cache.save(place, work.cells.at(place).key, version))
            {
                const std::lock_guard lock(m_finishing);
                m_made.push_back(place);
                return;
            }

            std::this_thread::sleep_for(k_pause);
        }

        VLX_WARN("The far version of the area {} could not be saved: {}", place.getName(), core::toUtf8(work.cache.getFile(place)));
    }

    void FarVersions::loadModel(Work& work, assets::AssetId id)
    {
        constexpr std::chrono::milliseconds k_pause{50};

        const Work::Model& model = work.models.at(id);
        const std::filesystem::path& path = work.job.models.at(id);
        const assets::ModelCache cache(work.job.cacheDirectory);

        if(work.meshes.addModel(cache, model.key, model.scales, m_cancelled) || m_cancelled)
            return;

        VLX_INFO("Importing {} for the far versions of {}", core::toUtf8(path.filename()), core::toUtf8(work.job.scene.filename()));
        ModelReader reader(m_threadPool, {path, id, work.job.cacheDirectory, {}, nullptr});

        while(!reader.waitFor(k_pause))
        {
            if(m_cancelled)
                reader.cancel();
        }

        const std::optional<ModelReader::Result> result = reader.take();

        if(m_cancelled)
            return;

        if(!result)
            VLX_WARN("{} could not be read, it is missing in the far versions of {}", core::toUtf8(path.filename()), core::toUtf8(work.job.scene.filename()));

        if(result && result->cacheKey && !result->cached)
            cache.save(*result->cacheKey, path, result->model);

        work.meshes.addModel(id, result ? result->model : assets::ModelData{}, model.scales);
    }
} //namespace vlx::engine
