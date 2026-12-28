#include "engine/model_loader.hpp"

#include "engine/components/missing_mesh.hpp"
#include "engine/components/static_mesh.hpp"
#include "engine/primitives.hpp"
#include "engine/scene.hpp"
#include "engine/upload.hpp"

#include "assets/mesh_optimizer.hpp"
#include "assets/mesh_packer.hpp"
#include "assets/model_cache.hpp"
#include "assets/texture_cache.hpp"
#include "load_budget.hpp"
#include "model_reader.hpp"
#include "model_textures.hpp"

#include "vellumix/core/log.hpp"
#include "vellumix/core/path.hpp"

#include <algorithm>
#include <array>
#include <chrono>
#include <iterator>
#include <optional>
#include <string>
#include <unordered_set>
#include <utility>

namespace vlx::engine
{
    namespace
    {
        constexpr GeometrySize k_minGeometry{.vertices = 64 * 1024, .indexWords = 128 * 1024, .groups = 2 * 1024};
        constexpr GeometrySize k_maxGeometry{.vertices = 8 * 1024 * 1024, .indexWords = 64 * 1024 * 1024, .groups = 512 * 1024};
    } //namespace

    struct ModelLoader::LoadingModel
    {
        std::filesystem::path path;
        assets::AssetId source;
        uint64_t sourceBytes{0};
        std::vector<LoadedCallback> onLoaded;

        std::unique_ptr<ModelReader> reader;
        std::optional<ModelReader::Result> read;

        assets::ImportSettings settings;
        LoadedModel loaded;
        MeshUpload upload;
        bool hasSmallTextures{false};
        Clock::duration uploadTime{0};

        bool isStarted() const
        {
            return reader || read;
        }

        float getFraction() const
        {
            constexpr float k_readShare = 0.8f;

            if(reader)
                return reader->getFraction() * k_readShare;

            if(!read || read->model.packedMeshes.empty())
                return 0.0f;

            return k_readShare + (1.0f - k_readShare) * static_cast<float>(upload.meshes.size()) / static_cast<float>(read->model.packedMeshes.size());
        }

        std::string getStep() const
        {
            const std::string name = core::toUtf8(path.stem());

            if(reader && reader->getStep() == ModelReader::Step::Importing)
                return "Importing " + name;

            if(reader && reader->getStep() == ModelReader::Step::MakingLevels)
                return "Making detail levels of " + name;

            return "Loading " + name;
        }
    };

    ModelLoader::ModelLoader(gpu::Device& device, AssetStore& assets, const assets::AssetDatabase& database, core::ThreadPool& threadPool) : m_device(device), m_assets(assets), m_database(database), m_threadPool(threadPool)
    {

    }

    ModelLoader::~ModelLoader() = default;

    const Model* ModelLoader::load(const std::filesystem::path& path)
    {
        const std::filesystem::path key = path.lexically_normal();

        if(!m_models.contains(key))
        {
            request(key);

            const auto place = findLoading(key);
            const std::unique_ptr<LoadingModel> loading = std::move(*place);
            m_loadingModels.erase(place);

            LoadBudget budget = LoadBudget::unlimited();
            complete(*loading, advance(*loading, budget));
        }

        const auto found = m_models.find(key);

        if(found == m_models.end())
            return nullptr;

        found->second.lastUse = ++m_useCounter;
        return &found->second.model;
    }

    void ModelLoader::loadInBackground(const std::filesystem::path& path, LoadedCallback onLoaded)
    {
        const std::filesystem::path key = path.lexically_normal();

        if(const auto found = m_models.find(key); found != m_models.end())
        {
            found->second.lastUse = ++m_useCounter;

            if(onLoaded)
                onLoaded(found->second.model);

            return;
        }

        LoadingModel& loading = request(key);

        if(onLoaded)
            loading.onLoaded.push_back(std::move(onLoaded));
    }

    void ModelLoader::loadInBackground(std::span<const assets::AssetId> ids)
    {
        for(const assets::AssetId id : ids)
        {
            if(const std::optional<std::filesystem::path> path = m_database.findPath(id))
                loadInBackground(*path);
        }

        m_placesMeshes = true;
        m_reportsMissing = true;
    }

    ModelLoader::LoadingModels::iterator ModelLoader::findLoading(const std::filesystem::path& key)
    {
        return std::ranges::find_if(m_loadingModels, [&key](const std::unique_ptr<LoadingModel>& loading) { return loading->path == key; });
    }

    const ModelLoader::LoadedModel* ModelLoader::findLoaded(assets::AssetId id) const
    {
        const std::optional<std::filesystem::path> path = m_database.findPath(id);
        const auto found = path ? m_models.find(path->lexically_normal()) : m_models.end();
        return found != m_models.end() ? &found->second : nullptr;
    }

    ModelLoader::LoadingModel& ModelLoader::request(const std::filesystem::path& key)
    {
        if(const auto existing = findLoading(key); existing != m_loadingModels.end())
            return **existing;

        LoadingModel& loading = *m_loadingModels.emplace_back(std::make_unique<LoadingModel>());
        loading.path = key;
        loading.source = m_database.findId(key).value_or(assets::AssetId{});

        if(const std::optional<assets::FileStamp> stamp = assets::readFileStamp(key))
            loading.sourceBytes = stamp->size;

        if(!loading.source.isValid())
            VLX_WARN("{} is not a project asset, scenes can not save its meshes", core::toUtf8(key));

        return loading;
    }

    void ModelLoader::startReading()
    {
        constexpr size_t k_maxModels = 8;
        constexpr uint64_t k_maxSourceBytes = 512 * 1024 * 1024;

        size_t models = 0;
        uint64_t sourceBytes = 0;

        for(const std::unique_ptr<LoadingModel>& loading : m_loadingModels)
        {
            sourceBytes += loading->sourceBytes;

            if(++models > k_maxModels || (models > 1 && sourceBytes > k_maxSourceBytes))
                return;

            startReading(*loading);
        }
    }

    void ModelLoader::startReading(LoadingModel& loading)
    {
        if(!loading.isStarted())
            loading.reader = std::make_unique<ModelReader>(m_threadPool, ModelReader::Source{loading.path, loading.source, m_database.getCacheDirectory()});
    }

    void ModelLoader::loadModels(LoadBudget& budget)
    {
        startReading();

        for(size_t i = 0; i < m_loadingModels.size() && m_loadingModels[i]->isStarted() && !budget.isSpent();)
        {
            const LoadState state = advance(*m_loadingModels[i], budget);

            if(state == LoadState::Waiting)
            {
                ++i;
                continue;
            }

            const std::unique_ptr<LoadingModel> loading = std::move(m_loadingModels[i]);
            m_loadingModels.erase(m_loadingModels.begin() + static_cast<std::ptrdiff_t>(i));
            m_finishedModelBytes += loading->sourceBytes;

            complete(*loading, state);
            startReading();
            i = 0;
        }
    }

    ModelLoader::LoadState ModelLoader::advance(LoadingModel& loading, LoadBudget& budget)
    {
        constexpr std::chrono::milliseconds k_reportInterval{30};

        if(!loading.read)
        {
            startReading(loading);

            while(!loading.reader->waitFor(budget.isUnlimited() ? k_reportInterval : std::chrono::milliseconds(0)))
            {
                if(!budget.isUnlimited())
                    return LoadState::Waiting;

                reportModels();
            }

            loading.read = loading.reader->take();
            loading.reader.reset();

            if(!loading.read)
                return LoadState::Failed;

            prepareUpload(loading);
        }

        const Clock::time_point start = Clock::now();
        const std::vector<assets::PackedMesh>& meshes = loading.read->model.packedMeshes;
        LoadState state = LoadState::Loaded;

        if(!loading.hasSmallTextures)
        {
            loading.hasSmallTextures = loading.loaded.textures->addSmallVersions(loading.loaded.model, budget);

            if(!loading.hasSmallTextures)
                state = LoadState::Waiting;
        }

        while(state == LoadState::Loaded && loading.upload.meshes.size() < meshes.size())
        {
            const assets::PackedMesh& mesh = meshes[loading.upload.meshes.size()];

            if(budget.isSpent())
                state = LoadState::Waiting;
            else if(uploadNextMesh(mesh, loading.loaded.model.materials, m_modelGeometry, loading.upload))
                budget.spend(GeometrySize::of(mesh).getBytes());
            else
                state = LoadState::Failed;
        }

        loading.uploadTime += Clock::now() - start;
        return state;
    }

    void ModelLoader::prepareUpload(LoadingModel& loading)
    {
        assets::AssetMeta meta;

        if(loading.source.isValid())
            assets::loadAssetMeta(assets::getMetaPath(loading.path), meta);

        loading.settings = std::move(meta.importSettings);

        const assets::TextureCache cache(m_database.getCacheDirectory(), m_database.getRoot());
        loading.loaded.textures = std::make_unique<ModelTextures>(m_device, m_assets, m_threadPool, cache, loading.read->model, loading.settings);

        if(m_loadingTextures.empty())
            loading.loaded.textures->startReading();

        for(const assets::PackedMesh& mesh : loading.read->model.packedMeshes)
            loading.upload.waiting += GeometrySize::of(mesh);

        loading.upload.meshes.reserve(loading.read->model.packedMeshes.size());
    }

    void ModelLoader::complete(LoadingModel& loading, LoadState state)
    {
        if(state == LoadState::Loaded)
        {
            addLoaded(loading);
            return;
        }

        VLX_ERROR("Failed to import {}", core::toUtf8(loading.path));
        remove(loading.loaded.model);
    }

    void ModelLoader::addLoaded(LoadingModel& loading)
    {
        assets::ModelData& source = loading.read->model;
        LoadedModel& loaded = loading.loaded;

        GeometrySize geometry;
        uint64_t levelBytes = 0;

        for(const assets::PackedMesh& mesh : source.packedMeshes)
        {
            geometry += GeometrySize::of(mesh);

            for(const assets::MeshPart& part : mesh.parts)
            {
                for(const assets::MeshLevel& level : part.levels)
                    levelBytes += level.indexCount * sizeof(uint32_t) / mesh.getIndicesPerWord();
            }
        }

        loaded.model.meshes.reserve(loading.upload.meshes.size());
        loaded.meshesByName.reserve(loading.upload.meshes.size());

        for(Mesh& mesh : loading.upload.meshes)
        {
            const assets::MeshSettings settings = loading.settings.getMesh(mesh.name);

            mesh.source = loading.source;
            mesh.detail = settings.detail;
            mesh.sway = settings.sway;

            std::string name = mesh.name;
            const MeshId id = m_assets.add(std::move(mesh));

            loaded.model.meshes.push_back(id);
            loaded.meshesByName.emplace(std::move(name), id);
        }

        VLX_INFO("Loaded {} from {}: {} meshes, {} instances, {} tris, load {:.1f} ms, upload {:.1f} ms",
            core::toUtf8(loading.path.filename()), loading.read->cached ? "the import cache" : "its source", source.packedMeshes.size(), source.instances.size(), source.getTriangleCount(), source.loadMs, std::chrono::duration<double, std::milli>(loading.uploadTime).count());
        VLX_INFO("Meshes: {:.1f} MB, {:.1f} MB of it for detail levels, {} triangle groups, made in {:.1f} ms",
            geometry.getBytes() / (1024.0 * 1024.0), levelBytes / (1024.0 * 1024.0), geometry.groups, loading.read->levelMs);
        VLX_INFO("Asset store: {} meshes, {} materials, {} textures", m_assets.getMeshCount(), m_assets.getMaterialCount(), m_assets.getTextureCount());

        loaded.model.instances = source.instances;

        m_threadPool.submit([cache = assets::ModelCache(m_database.getCacheDirectory()), path = loading.path, read = std::move(*loading.read)]
        {
            if(read.cacheKey && !read.cached)
                cache.save(*read.cacheKey, path, read.model);
        });

        if(loaded.textures->isComplete())
            warnIfFull();
        else
            m_loadingTextures.push_back(loading.path);

        loaded.lastUse = ++m_useCounter;

        const Model& model = m_models.emplace(loading.path, std::move(loaded)).first->second.model;
        m_placesMeshes = true;

        for(const LoadedCallback& onLoaded : loading.onLoaded)
            onLoaded(model);
    }

    void ModelLoader::placeMeshes()
    {
        constexpr std::chrono::milliseconds k_interval{250};

        if(!m_placesMeshes || (!m_loadingModels.empty() && Clock::now() - m_lastPlaced < k_interval))
            return;

        std::unordered_map<assets::AssetId, const LoadedModel*> models;
        std::vector<std::pair<Entity, MeshId>> places;

        for(Scene* scene : m_openScenes)
        {
            scene->each<components::MissingMesh>([&](Entity entity, const components::MissingMesh& missing)
            {
                const auto [model, isNew] = models.try_emplace(missing.asset);

                if(isNew)
                    model->second = findLoaded(missing.asset);

                if(!model->second)
                    return;

                if(const auto mesh = model->second->meshesByName.find(missing.mesh); mesh != model->second->meshesByName.end())
                    places.emplace_back(entity, mesh->second);
            });
        }

        for(auto& [entity, mesh] : places)
        {
            entity.remove<components::MissingMesh>();
            entity.add<components::StaticMesh>(components::StaticMesh{mesh});
        }

        m_placesMeshes = false;
        m_lastPlaced = Clock::now();
    }

    void ModelLoader::reportMissingMeshes()
    {
        if(!m_reportsMissing || m_placesMeshes || !m_loadingModels.empty())
            return;

        std::unordered_set<assets::AssetId> reported;

        for(Scene* scene : m_openScenes)
        {
            scene->each<components::MissingMesh>([&reported](Entity, const components::MissingMesh& missing)
            {
                if(reported.insert(missing.asset).second)
                    VLX_WARN("Asset {} is missing or incomplete, last seen at {}", missing.asset.toString(), missing.lastPath);
            });
        }

        m_reportsMissing = false;
    }

    MeshId ModelLoader::loadPrimitive(Primitive primitive)
    {
        if(const auto found = m_primitives.find(primitive); found != m_primitives.end())
            return found->second;

        assets::MeshData data;

        switch(primitive)
        {
            case Primitive::Cube: data = Primitives::cube(); break;
            case Primitive::Sphere: data = Primitives::sphere(0.5f); break;
            case Primitive::None: return {};
        }

        Material material;
        material.name = "Default";
        material.baseColorFactor = math::Vec4(0.8f, 0.8f, 0.8f, 1.0f);

        assets::MeshPacker packer(data);
        packer.snapPositions();

        assets::MeshOptimizer optimizer(data);
        optimizer.addLevels();
        optimizer.reorder();

        const assets::PackedMesh packed = packer.pack();
        const std::array<MaterialId, 1> materials{m_assets.add(std::move(material))};

        MeshUpload upload;
        upload.waiting = GeometrySize::of(packed);

        if(!uploadNextMesh(packed, materials, m_primitiveGeometry, upload))
            return {};

        upload.meshes.front().primitive = primitive;
        return m_primitives.emplace(primitive, m_assets.add(std::move(upload.meshes.front()))).first->second;
    }

    std::optional<ModelImport> ModelLoader::readImport(const std::filesystem::path& path)
    {
        assets::AssetMeta meta;

        if(!assets::loadAssetMeta(assets::getMetaPath(path), meta) || !load(path))
            return std::nullopt;

        const LoadedModel& loaded = m_models.at(path.lexically_normal());

        ModelImport result;
        result.settings = std::move(meta.importSettings);
        result.hasPackedSpecular = loaded.textures->hasPackedSpecular();

        for(const assets::MaterialData& material : loaded.textures->getMaterials())
        {
            ModelImport::MaterialGuess& guess = result.materials.emplace_back();
            guess.name = material.name;
            guess.alphaMode = loaded.textures->guessAlphaMode(material);
            guess.hasTexture = material.baseColorTexture != assets::MaterialData::k_noTexture;
            guess.canCompress = loaded.textures->canCompress(material);
        }

        for(const MeshId id : loaded.model.meshes)
        {
            const Mesh* mesh = m_assets.get(id);
            result.meshes.push_back(mesh->name);

            for(const MeshSection& section : mesh->sections)
                result.triangleCount += section.indexCount / 3;
        }

        std::optional<math::AABB> bounds;

        for(const assets::MeshInstance& instance : loaded.model.instances)
        {
            const Mesh* mesh = m_assets.get(loaded.model.meshes[instance.meshIndex]);

            components::Transform transform;
            transform.position = instance.position;
            transform.rotation = instance.rotation;
            transform.scale = instance.scale;

            const math::AABB box = math::transform(mesh->bounds, transform.matrix());
            bounds = bounds ? math::merge(*bounds, box) : box;
        }

        result.bounds = bounds.value_or(math::AABB{});
        return result;
    }

    bool ModelLoader::changeSettings(const std::filesystem::path& path, const assets::ImportSettings& settings)
    {
        const std::filesystem::path key = path.lexically_normal();
        const std::optional<assets::AssetId> id = m_database.findId(key);

        if(!id)
        {
            VLX_ERROR("{} is not a project asset, it cannot keep import settings", core::toUtf8(path));
            return false;
        }

        if(!assets::saveAssetMeta(assets::getMetaPath(key), {*id, settings}))
            return false;

        if(findLoading(key) != m_loadingModels.end())
            load(key);

        const auto found = m_models.find(key);

        if(found == m_models.end())
            return true;

        LoadedModel& loaded = found->second;

        for(const MeshId mesh : loaded.model.meshes)
            m_assets.setSettings(mesh, settings.getMesh(m_assets.get(mesh)->name));

        const bool wasLoading = !loaded.textures->isComplete();
        loaded.textures->changeSettings(settings, loaded.model);

        if(!wasLoading && !loaded.textures->isComplete())
        {
            loaded.hasRoom = true;
            m_loadingTextures.push_back(key);
        }

        return true;
    }

    void ModelLoader::update()
    {
        std::erase_if(m_cancelledReaders, [](const std::unique_ptr<ModelReader>& reader) { return reader->waitFor(std::chrono::milliseconds(0)); });

        if(!isLoading())
            return;

        countFrame();

        LoadBudget budget = LoadBudget::ofOneFrame();
        loadModels(budget);
        placeMeshes();
        reportMissingMeshes();

        while(!m_loadingTextures.empty() && !budget.isSpent())
        {
            const std::optional<uint64_t> size = loadNextTexture(false);

            if(!size)
                break;

            budget.spend(*size);
        }

        if(m_loadingModels.empty())
            reportTextures();
        else
            reportModels();
    }

    bool ModelLoader::isLoading() const
    {
        return !m_loadingModels.empty() || !m_loadingTextures.empty() || m_placesMeshes || m_reportsMissing || m_times;
    }

    bool ModelLoader::hasMissingTextures() const
    {
        return std::ranges::any_of(m_loadingTextures, [this](const std::filesystem::path& path)
        {
            const LoadedModel& loaded = m_models.at(path);
            return loaded.textures->hasMissing(loaded.model);
        });
    }

    void ModelLoader::finishModels()
    {
        LoadBudget budget = LoadBudget::unlimited();
        loadModels(budget);
        placeMeshes();
        reportMissingMeshes();
    }

    void ModelLoader::finishLoading()
    {
        finishModels();

        while(!m_loadingTextures.empty())
        {
            loadNextTexture(true);
            reportTextures();
        }

        m_times.reset();
    }

    void ModelLoader::cancelLoading()
    {
        for(const std::unique_ptr<LoadingModel>& loading : m_loadingModels)
        {
            if(loading->reader)
            {
                loading->reader->cancel();
                m_cancelledReaders.push_back(std::move(loading->reader));
            }

            remove(loading->loaded.model);
        }

        m_loadingModels.clear();
        m_finishedModelBytes = 0;
        m_placesMeshes = false;
        m_reportsMissing = false;
    }

    void ModelLoader::countFrame()
    {
        const Clock::time_point now = Clock::now();

        if(!m_times)
        {
            m_times = LoadTimes{now, now};
            return;
        }

        m_times->longestFrame = std::max(m_times->longestFrame, now - m_times->lastFrame);
        m_times->lastFrame = now;
        ++m_times->frameCount;

        if(!m_loadingModels.empty() || !m_loadingTextures.empty() || m_placesMeshes)
            return;

        VLX_INFO("Everything is loaded after {:.2f} s and {} frames, the longest frame took {:.1f} ms",
            std::chrono::duration<double>(now - m_times->start).count(), m_times->frameCount, std::chrono::duration<double, std::milli>(m_times->longestFrame).count());

        m_times.reset();
    }

    std::optional<uint64_t> ModelLoader::loadNextTexture(bool wait)
    {
        const std::filesystem::path path = m_loadingTextures.front();
        LoadedModel& loaded = m_models.at(path);

        const std::optional<uint64_t> size = loaded.textures->takeNext(wait);

        if(size)
        {
            if(*size > 0 && loaded.hasRoom)
            {
                const bool hasRoom = makeRoom(*size);

                if(!m_models.contains(path))
                    return size;

                loaded.hasRoom = hasRoom;
            }

            loaded.textures->uploadTaken();
        }

        loaded.textures->showArrived(loaded.model);

        if(loaded.textures->isComplete())
        {
            m_finishedTextureBytes += loaded.textures->getTotalBytes();
            loaded.textures->logResult(path);
            m_loadingTextures.pop_front();
            warnIfFull();
        }

        return size;
    }

    void ModelLoader::setPhase(LoadProgress::Phase phase)
    {
        if(m_progress.phase != phase || m_progress.fraction >= 1.0f)
            m_progress = {phase, {}, 0.0f};
    }

    void ModelLoader::reportModels()
    {
        if(m_loadingModels.empty())
            return;

        double totalBytes = static_cast<double>(m_finishedModelBytes);
        double readBytes = totalBytes;

        for(const std::unique_ptr<LoadingModel>& loading : m_loadingModels)
        {
            totalBytes += static_cast<double>(loading->sourceBytes);
            readBytes += static_cast<double>(loading->sourceBytes) * loading->getFraction();
        }

        setPhase(LoadProgress::Phase::Scene);
        m_progress.step = m_loadingModels.front()->getStep();
        report(totalBytes > 0.0 ? static_cast<float>(readBytes / totalBytes) : 0.0f);
    }

    void ModelLoader::reportTextures()
    {
        m_finishedModelBytes = 0;
        setPhase(LoadProgress::Phase::Textures);

        if(m_loadingTextures.empty())
        {
            m_finishedTextureBytes = 0;
            report(1.0f);
            return;
        }

        uint64_t totalBytes = m_finishedTextureBytes;
        uint64_t readBytes = m_finishedTextureBytes;

        for(const std::filesystem::path& path : m_loadingTextures)
        {
            const ModelTextures& textures = *m_models.at(path).textures;
            totalBytes += textures.getTotalBytes();
            readBytes += textures.getReadBytes();
        }

        m_progress.step = "Textures of " + core::toUtf8(m_loadingTextures.front().stem());
        report(totalBytes > 0 ? static_cast<float>(static_cast<double>(readBytes) / static_cast<double>(totalBytes)) : 0.0f);
    }

    void ModelLoader::report(float fraction)
    {
        m_progress.fraction = std::clamp(fraction, m_progress.fraction, 1.0f);

        if(onProgress)
            onProgress(m_progress);
    }

    void ModelLoader::setOpenScenes(std::vector<Scene*> scenes)
    {
        m_openScenes = std::move(scenes);
    }

    void ModelLoader::freeUnused()
    {
        makeRoom(0);
    }

    void ModelLoader::unloadAll()
    {
        const bool wasLoading = isLoading();

        cancelLoading();
        m_loadingTextures.clear();
        m_models.clear();
        m_primitives.clear();
        m_assets.clear();

        m_device.waitIdle();

        if(wasLoading)
            reportTextures();
    }

    void ModelLoader::removeOutdatedImports()
    {
        std::unordered_set<assets::AssetId> existing;
        m_database.eachAsset([&existing](assets::AssetId id, const std::filesystem::path&) { existing.insert(id); });

        if(existing.empty())
            return;

        const assets::ModelCache models(m_database.getCacheDirectory());
        const assets::TextureCache textures(m_database.getCacheDirectory(), m_database.getRoot());

        m_threadPool.submit([models, textures, existing = std::move(existing)]
        {
            const size_t removed = models.removeOutdated(existing) + textures.removeOutdated();

            if(removed > 0)
                VLX_INFO("Import cache: removed {} files that nothing needs any more", removed);
        });
    }

    bool ModelLoader::fitsInMemory(uint64_t bytes) const
    {
        constexpr double k_usableShare = 0.8;

        gpu::MemoryHeapStats memory;

        for(const gpu::MemoryHeapStats& heap : m_device.getMemoryStats().heaps)
        {
            if(heap.deviceLocal && heap.size > memory.size)
                memory = heap;
        }

        return memory.usage + bytes <= memory.budget * k_usableShare + memory.spare;
    }

    void ModelLoader::warnIfFull() const
    {
        if(!fitsInMemory(0))
            VLX_WARN("Video memory is running low, and every other loaded model is used by an open scene");
    }

    bool ModelLoader::makeRoom(uint64_t bytes)
    {
        while(!fitsInMemory(bytes))
        {
            const auto oldest = findOldestUnused();

            if(oldest == m_models.end())
                return false;

            VLX_INFO("Video memory is running low, freed {}: no open scene uses it", core::toUtf8(oldest->first.filename()));

            remove(oldest->second.model);
            std::erase(m_loadingTextures, oldest->first);
            m_models.erase(oldest);
            m_device.waitIdle();
        }

        return true;
    }

    ModelLoader::LoadedModels::iterator ModelLoader::findOldestUnused()
    {
        std::unordered_set<uint32_t> usedMeshes;
        std::unordered_set<assets::AssetId> wantedAssets;

        for(Scene* scene : m_openScenes)
        {
            scene->each<components::StaticMesh>([&](Entity, const components::StaticMesh& staticMesh)
            {
                if(m_assets.get(staticMesh.mesh))
                    usedMeshes.insert(staticMesh.mesh.index);
            });

            scene->each<components::MissingMesh>([&](Entity, const components::MissingMesh& missing) { wantedAssets.insert(missing.asset); });
        }

        auto oldest = m_models.end();

        for(auto entry = m_models.begin(); entry != m_models.end(); ++entry)
        {
            const std::optional<assets::AssetId> source = m_database.findId(entry->first);

            const bool wanted = source && wantedAssets.contains(*source);
            const bool used = std::ranges::any_of(entry->second.model.meshes, [&](MeshId mesh) { return usedMeshes.contains(mesh.index); });

            if(!wanted && !used && (oldest == m_models.end() || entry->second.lastUse < oldest->second.lastUse))
                oldest = entry;
        }

        return oldest;
    }

    void ModelLoader::remove(const Model& model)
    {
        for(const MeshId mesh : model.meshes)
            m_assets.remove(mesh);

        for(const MaterialId material : model.materials)
            m_assets.remove(material);

        for(const TextureId texture : model.textures)
            m_assets.remove(texture);
    }

    bool ModelLoader::uploadNextMesh(const assets::PackedMesh& mesh, std::span<const MaterialId> materials, GeometryBuffers& buffers, MeshUpload& upload)
    {
        const GeometrySize size = GeometrySize::of(mesh);
        std::optional<GeometryRange> range;

        if(upload.buffer)
            range = upload.buffer->allocate(size);

        if(!range)
        {
            std::optional<GeometryPlace> place = findPlace(mesh, upload.waiting, buffers);

            if(!place)
                return false;

            upload.buffer = std::move(place->buffer);
            range = std::move(place->range);
        }

        upload.waiting -= size;
        return uploadMesh(upload.buffer, std::move(*range), mesh, materials, upload.meshes.emplace_back());
    }

    std::optional<ModelLoader::GeometryPlace> ModelLoader::findPlace(const assets::PackedMesh& mesh, const GeometrySize& waiting, GeometryBuffers& buffers)
    {
        const GeometrySize size = GeometrySize::of(mesh);

        std::erase_if(buffers, [](const std::weak_ptr<GeometryBuffer>& buffer) { return buffer.expired(); });

        for(const std::weak_ptr<GeometryBuffer>& existing : buffers)
        {
            const std::shared_ptr<GeometryBuffer> buffer = existing.lock();

            if(!buffer || !buffer->hasRoom(waiting))
                continue;

            if(std::optional<GeometryRange> range = buffer->allocate(size))
                return GeometryPlace{buffer, std::move(*range)};
        }

        GeometrySize room = waiting.clamp(k_minGeometry, k_maxGeometry);
        room.vertices = std::max(room.vertices, size.vertices);
        room.indexWords = std::max(room.indexWords, size.indexWords);
        room.groups = std::max(room.groups, size.groups);

        makeRoom(room.getBytes());

        const std::shared_ptr<GeometryBuffer> buffer = GeometryBuffer::create(m_device, room);

        if(!buffer)
            return std::nullopt;

        std::optional<GeometryRange> range = buffer->allocate(size);

        if(!range)
        {
            VLX_ERROR("Mesh {} has no vertices or no triangles", mesh.name);
            return std::nullopt;
        }

        buffers.push_back(buffer);
        return GeometryPlace{buffer, std::move(*range)};
    }
} //namespace vlx::engine
