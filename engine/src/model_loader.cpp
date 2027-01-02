#include "engine/model_loader.hpp"

#include "engine/assets/picture_cache.hpp"
#include "engine/assets/shader_cache.hpp"
#include "engine/components/name.hpp"
#include "engine/components/static_mesh.hpp"
#include "engine/game_pack.hpp"
#include "engine/model_importer.hpp"
#include "engine/played_world.hpp"
#include "engine/primitives.hpp"
#include "engine/upload.hpp"

#include "assets/material_unpacker.hpp"
#include "assets/mesh_optimizer.hpp"
#include "assets/mesh_packer.hpp"
#include "assets/model_cache.hpp"
#include "assets/texture_cache.hpp"
#include "assets/texture_density.hpp"
#include "far/far_cache.hpp"
#include "far/far_materials.hpp"
#include "load_budget.hpp"
#include "model_reader.hpp"
#include "model_settings.hpp"
#include "model_textures.hpp"
#include "pack/pack_file.hpp"
#include "pack/pack_names.hpp"
#include "probe_file.hpp"
#include "streamed_textures.hpp"
#include "terrain_meshes.hpp"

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
        constexpr GeometrySize k_maxGeometry{.vertices = 8 * 1024 * 1024, .indexWords = 64 * 1024 * 1024, .groups = 512 * 1024};
        constexpr size_t k_objectsPerCheck = 32;
        constexpr size_t k_meshesPerCheck = 64;
        constexpr std::chrono::milliseconds k_addTime{1};
        constexpr std::chrono::milliseconds k_removeTime{1};
    } //namespace

    struct ModelLoader::LoadingModel
    {
        std::filesystem::path path;
        assets::AssetId source;
        uint64_t sourceBytes{0};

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

            return k_readShare + (1.0f - k_readShare) * static_cast<float>(loaded.model.meshes.size()) / static_cast<float>(read->model.packedMeshes.size());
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

    ModelLoader::ModelLoader(gpu::Device& device, AssetStore& assets, const assets::AssetDatabase& database, FileStreamer& streamer, core::ThreadPool& threadPool)
        : m_device(device), m_assets(assets), m_database(database), m_threadPool(threadPool), m_streamedTextures(std::make_unique<StreamedTextures>(device, assets, streamer, threadPool)),
          m_terrainMeshes(std::make_unique<TerrainMeshes>(assets, threadPool)), m_farMaterials(std::make_unique<FarMaterials>(device, assets, database, threadPool, *m_streamedTextures))
    {
        m_farWorld = std::make_unique<FarWorld>(streamer, assets, FarResources{
            .findMaterials = [this](const std::vector<FarMaterial>& materials) { return m_farMaterials->find(materials); },
            .getFreeMemory = [this] { return getFreeMemory(); },
            .freeMaterials = [this] { m_farMaterials->clear(); }
        });

        m_device.reserveUploadRoom();
    }

    ModelLoader::ModelLoader(gpu::Device& device, AssetStore& assets, const GamePack& pack, FileStreamer& streamer, core::ThreadPool& threadPool) : ModelLoader(device, assets, pack.getDatabase(), streamer, threadPool)
    {
        m_pack = pack.getFile();
        m_farMaterials->setPack(m_pack);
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

    void ModelLoader::loadInBackground(const std::filesystem::path& path)
    {
        const std::filesystem::path key = path.lexically_normal();

        if(const auto found = m_models.find(key); found != m_models.end())
            found->second.lastUse = ++m_useCounter;
        else
            request(key);
    }

    void ModelLoader::loadInBackground(std::span<const assets::AssetId> ids)
    {
        for(const assets::AssetId id : ids)
        {
            if(const std::optional<std::filesystem::path> path = m_database.findPath(id))
                loadInBackground(*path);
        }

        m_placesMeshes = true;
        m_loadsOwnMaterials = true;
        m_reportsMissing = true;
    }

    void ModelLoader::loadFor(std::span<const Entity> entities)
    {
        std::unordered_map<assets::AssetId, const LoadedModel*> models;

        for(Entity entity : entities)
        {
            if(auto* materials = entity.get<components::OwnMaterials>())
            {
                for(const assets::AssetReference& missingFile : loadMaterials(*materials))
                    reportMissing(missingFile);
            }

            if(auto* decal = entity.get<components::Decal>(); decal && !loadMaterial(*decal))
                reportMissing(decal->material);

            const auto* missing = entity.get<components::MissingMesh>();

            if(!missing)
                continue;

            const auto [model, isNew] = models.try_emplace(missing->asset);

            if(isNew)
                model->second = findOrLoad(*missing);

            if(!model->second)
                continue;

            const auto mesh = model->second->meshesByName.find(missing->mesh);

            if(mesh == model->second->meshesByName.end())
            {
                reportMissing({missing->asset, missing->lastPath});
                continue;
            }

            entity.remove<components::MissingMesh>();
            entity.add<components::StaticMesh>(components::StaticMesh{mesh->second});
        }
    }

    bool ModelLoader::isLoadingFor(Entity entity) const
    {
        if(m_loadingModels.empty())
            return false;

        if(const auto* missing = entity.get<components::MissingMesh>(); missing && isLoading(missing->asset))
            return true;

        if(const auto* decal = entity.get<components::Decal>(); decal && isLoading(decal->material.asset))
            return true;

        const auto* materials = entity.get<components::OwnMaterials>();
        return materials && std::ranges::any_of(materials->getFiles(), [&](const auto& material) { return isLoading(material.second.asset); });
    }

    bool ModelLoader::isLoading(assets::AssetId source) const
    {
        return std::ranges::any_of(m_loadingModels, [source](const std::unique_ptr<LoadingModel>& loading) { return loading->source == source; });
    }

    void ModelLoader::keepLoaded(std::vector<assets::AssetId> files)
    {
        m_keptFiles = std::move(files);

        for(const assets::AssetId file : m_keptFiles)
        {
            if(const std::optional<std::filesystem::path> path = m_database.findPath(file))
                loadInBackground(*path);
        }
    }

    bool ModelLoader::isLoadingKept() const
    {
        return std::ranges::any_of(m_keptFiles, [this](assets::AssetId file) { return isLoading(file); });
    }

    PlayedModels ModelLoader::makePlayedModels()
    {
        return {
            .loadPrimitive = [this](Primitive primitive) { return loadPrimitive(primitive); },
            .loadFor = [this](std::span<const Entity> entities) { loadFor(entities); },
            .isLoadingFor = [this](Entity entity) { return isLoadingFor(entity); },
            .farWorld = m_farWorld.get()
        };
    }

    const ModelLoader::LoadedModel* ModelLoader::findOrLoad(const components::MissingMesh& missing)
    {
        if(m_failedModels.contains(missing.asset))
            return nullptr;

        const std::optional<std::filesystem::path> path = m_database.findPath(missing.asset);

        if(!path)
        {
            reportMissing({missing.asset, missing.lastPath});
            return nullptr;
        }

        loadInBackground(*path);
        return findLoaded(missing.asset);
    }

    void ModelLoader::reportMissing(const assets::AssetReference& missing)
    {
        if(m_reportedAssets.insert(missing.asset).second)
            VLX_WARN("Asset {} is missing or incomplete, last seen at {}", missing.asset.toString(), missing.lastPath);
    }

    void ModelLoader::addToScene(Scene& scene, const std::filesystem::path& path, AddedCallback onAdded)
    {
        m_newObjects.push_back({&scene, path.lexically_normal(), std::move(onAdded), {}, 0});
        loadInBackground(path);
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

        if(const std::optional<FilePlace> place = m_pack ? m_pack->find(pack::getModelName(loading.source)) : std::nullopt)
            loading.sourceBytes = place->size;
        else if(const std::optional<assets::FileStamp> stamp = assets::readFileStamp(key))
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
        if(loading.isStarted())
            return;

        ModelReader::Source source{loading.path, loading.source, m_database.getCacheDirectory(), {}, m_pack};

        if(!m_pack)
            source.materials = findModelMaterials(m_database, loading.path, readModelSettings(m_database, loading.path));

        loading.reader = std::make_unique<ModelReader>(m_threadPool, std::move(source));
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

            if(state == LoadState::Failed && onFailed)
                onFailed(loading->path);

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

            prepareUpload(loading, budget.isUnlimited());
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

        while(state == LoadState::Loaded && loading.loaded.model.meshes.size() < meshes.size())
        {
            const assets::PackedMesh& mesh = meshes[loading.loaded.model.meshes.size()];
            state = uploadNextMesh(mesh, m_modelGeometry, loading.upload, budget);

            if(state == LoadState::Loaded)
                addMesh(loading, mesh);
        }

        loading.uploadTime += Clock::now() - start;
        return state;
    }

    void ModelLoader::prepareUpload(LoadingModel& loading, bool waits)
    {
        const std::vector<assets::PackedMesh>& meshes = loading.read->model.packedMeshes;

        for(const assets::PackedMesh& mesh : meshes)
            loading.upload.waiting += GeometrySize::of(mesh);

        loading.loaded.meshBytes = loading.upload.waiting.getBytes();
        loading.loaded.model.meshes.reserve(meshes.size());
        loading.loaded.meshesByName.reserve(meshes.size());

        if(!waits && !meshes.empty() && !findPlace(GeometrySize::of(meshes.front()), loading.upload.waiting, m_modelGeometry))
            prepareGeometry(GeometrySize::of(meshes.front()), loading.upload);

        std::optional<ModelReader::Packed>& packed = loading.read->packed;
        loading.settings = packed ? std::move(packed->settings) : readModelSettings(m_database, loading.path);

        MaterialTextures materials = packed ? MaterialTextures(m_database, std::move(packed->materials)) : MaterialTextures(m_database, loading.read->model, loading.settings, loading.read->materials);
        loading.loaded.textures = std::make_unique<ModelTextures>(m_device, m_assets, m_threadPool, m_database, std::move(materials), m_streamedTextures.get());
        loading.loaded.textures->setMaximumSize(getLargestTextureSide(m_textureQuality));

        if(m_loadingTextures.empty())
            loading.loaded.textures->startReading();
    }

    void ModelLoader::addMesh(LoadingModel& loading, const assets::PackedMesh& packed)
    {
        const assets::MeshSettings settings = loading.settings.getMesh(packed.name);

        Mesh mesh = makeMesh(loading.upload.buffer, *std::exchange(loading.upload.range, std::nullopt), packed, loading.loaded.model.materials);
        mesh.source = loading.source;
        mesh.detail = settings.detail;
        mesh.sway = settings.sway;

        const MeshId id = m_assets.add(std::move(mesh));
        loading.loaded.model.meshes.push_back(id);
        loading.loaded.meshesByName.emplace(packed.name, id);
    }

    void ModelLoader::complete(LoadingModel& loading, LoadState state)
    {
        if(state == LoadState::Loaded)
        {
            addLoaded(loading);
            return;
        }

        VLX_ERROR("Failed to import {}", core::toUtf8(loading.path));
        m_failedModels.insert(loading.source);
        std::erase_if(m_newObjects, [&loading](const NewObjects& objects) { return objects.model == loading.path; });
        removeLater(loading.loaded.model, loading.loaded.meshBytes);
    }

    void ModelLoader::addLoaded(LoadingModel& loading)
    {
        LoadedModel& loaded = loading.loaded;
        ModelReader::Result& result = *loading.read;

        if(loading.path.extension() == assets::k_materialExtension)
            VLX_INFO("Loaded material {}", core::toUtf8(loading.path.filename()));
        else
            logMeshes(loading);

        VLX_INFO("Asset store: {} meshes, {} materials, {} textures", m_assets.getMeshCount(), m_assets.getMaterialCount(), m_assets.getTextureCount());

        const bool isSaved = result.cached || !result.cacheKey;
        loaded.model.instances = isSaved ? std::move(result.model.instances) : result.model.instances;

        m_threadPool.submit([cache = assets::ModelCache(m_database.getCacheDirectory()), path = loading.path, read = std::move(result)]
        {
            if(read.cacheKey && !read.cached)
                cache.save(*read.cacheKey, path, read.model);
        });

        if(loaded.textures->isComplete())
            warnIfFull();
        else
            m_loadingTextures.push_back(loading.path);

        loaded.lastUse = ++m_useCounter;

        m_models.emplace(loading.path, std::move(loaded));
        m_placesMeshes = true;
    }

    void ModelLoader::logMeshes(const LoadingModel& loading)
    {
        const assets::ModelData& source = loading.read->model;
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

        const char* origin = loading.read->cached ? "the import cache" : "its source";

        VLX_INFO("Loaded {} from {}: {} meshes, {} instances, {} tris, load {:.1f} ms, upload {:.1f} ms",
            core::toUtf8(loading.path.filename()), loading.read->packed ? "the game data" : origin, source.packedMeshes.size(), source.instances.size(), source.getTriangleCount(), source.loadMs, std::chrono::duration<double, std::milli>(loading.uploadTime).count());
        VLX_INFO("Meshes: {:.1f} MB, {:.1f} MB of it for detail levels, {} triangle groups, made in {:.1f} ms",
            geometry.getBytes() / (1024.0 * 1024.0), levelBytes / (1024.0 * 1024.0), geometry.groups, loading.read->levelMs);
    }

    bool ModelLoader::isAdding() const
    {
        return !m_newObjects.empty() || !m_places.empty() || m_placesMeshes;
    }

    void ModelLoader::addNewObjects(Clock::time_point end)
    {
        for(size_t i = 0; i < m_newObjects.size() && Clock::now() < end;)
        {
            const auto model = m_models.find(m_newObjects[i].model);

            if(model == m_models.end())
            {
                ++i;
                continue;
            }

            if(!addObjects(m_newObjects[i], model->second.model, end))
                return;

            const NewObjects added = std::move(m_newObjects[i]);
            m_newObjects.erase(m_newObjects.begin() + static_cast<std::ptrdiff_t>(i));

            if(added.onAdded && added.root.isValid())
                added.onAdded(added.root);
        }
    }

    bool ModelLoader::addObjects(NewObjects& objects, const Model& model, Clock::time_point end)
    {
        const bool hasGroup = model.instances.size() > 1;

        if(hasGroup && objects.addedCount == 0)
        {
            objects.root = objects.scene->createEntity();
            objects.root.add<components::Name>(components::Name{core::toUtf8(objects.model.stem())});
        }

        while(objects.addedCount < model.instances.size())
        {
            if(hasGroup && !objects.root.isValid())
                return true;

            const assets::MeshInstance& instance = model.instances[objects.addedCount];

            Entity entity = objects.scene->createEntity();
            entity.setParent(objects.root);
            entity.transform().position = instance.position;
            entity.transform().rotation = instance.rotation;
            entity.transform().scale = instance.scale;
            entity.add<components::Name>(components::Name{instance.name});
            entity.add<components::StaticMesh>(components::StaticMesh{model.meshes[instance.meshIndex]});

            if(!hasGroup)
                objects.root = entity;

            if(++objects.addedCount % k_objectsPerCheck == 0 && Clock::now() >= end)
                return false;
        }

        return true;
    }

    void ModelLoader::findPlaces()
    {
        std::unordered_map<assets::AssetId, const LoadedModel*> models;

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
                    m_places.push_back({entity, mesh->second});
            });
        }

        std::ranges::reverse(m_places);
        m_placesMeshes = false;
        m_lastPlaced = Clock::now();
    }

    void ModelLoader::placeMeshes(Clock::time_point end)
    {
        constexpr std::chrono::milliseconds k_interval{250};

        if(m_places.empty() && m_placesMeshes && (m_loadingModels.empty() || Clock::now() - m_lastPlaced >= k_interval))
            findPlaces();

        for(size_t count = 1; !m_places.empty(); ++count)
        {
            MeshPlace place = m_places.back();
            m_places.pop_back();

            if(place.entity.isValid() && place.entity.get<components::MissingMesh>())
            {
                place.entity.remove<components::MissingMesh>();
                place.entity.add<components::StaticMesh>(components::StaticMesh{place.mesh});
            }

            if(count % k_objectsPerCheck == 0 && Clock::now() >= end)
                return;
        }
    }

    void ModelLoader::loadOwnMaterials()
    {
        if(!m_loadsOwnMaterials || !m_loadingModels.empty())
            return;

        std::unordered_set<std::string> missing;
        m_failedModels.clear();

        for(Scene* scene : m_openScenes)
        {
            scene->each<components::OwnMaterials>([&](Entity, components::OwnMaterials& materials)
            {
                for(const assets::AssetReference& file : loadMaterials(materials))
                    missing.insert(file.lastPath);
            });

            scene->each<components::Decal>([&](Entity, components::Decal& decal)
            {
                if(!loadMaterial(decal))
                    missing.insert(decal.material.lastPath);
            });
        }

        if(!missing.empty())
            VLX_WARN("{} materials that objects of the scene use are missing, for example {}. These objects show the material of their model, and these decals are invisible", missing.size(), *missing.begin());

        m_loadsOwnMaterials = false;
    }

    std::vector<assets::AssetReference> ModelLoader::loadMaterials(components::OwnMaterials& materials)
    {
        const components::OwnMaterials::Files files = materials.getFiles();
        std::vector<assets::AssetReference> missing;

        for(const auto& [modelMaterial, file] : files)
        {
            const std::optional<assets::AssetReference> current = loadMaterial(file);

            if(!current)
                missing.push_back(file);
            else if(current->asset != file.asset)
                materials.set(modelMaterial, *current);
        }

        return missing;
    }

    bool ModelLoader::loadMaterial(components::Decal& decal)
    {
        if(!decal.hasMaterial())
            return true;

        const std::optional<assets::AssetReference> current = loadMaterial(decal.material);

        if(current && current->asset != decal.material.asset)
            decal.material = *current;

        return current.has_value();
    }

    std::optional<assets::AssetReference> ModelLoader::loadMaterial(const assets::AssetReference& file)
    {
        const std::optional<std::filesystem::path> path = m_database.findPath(file);
        const assets::AssetReference current = path ? m_database.makeReference(*path) : assets::AssetReference{};

        if(!current.asset.isValid())
            return std::nullopt;

        if(!m_assets.findMaterial(current.asset).valid() && !m_failedModels.contains(current.asset))
            loadInBackground(*path);

        return current;
    }

    void ModelLoader::reportMissingMeshes()
    {
        if(!m_reportsMissing || m_placesMeshes || !m_places.empty() || !m_loadingModels.empty())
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

        if(primitive == Primitive::None)
            return {};

        assets::MeshData data = Primitives::make(primitive);
        assets::MeshPacker packer(data);
        packer.snapPositions();

        assets::MeshOptimizer optimizer(data);
        optimizer.addLevels();
        assets::TextureDensity::measure(data);
        optimizer.reorder();

        const assets::PackedMesh packed = packer.pack();
        const std::array<MaterialId, 1> materials{m_assets.add(Primitives::makeMaterial())};

        MeshUpload upload;
        upload.waiting = GeometrySize::of(packed);
        LoadBudget budget = LoadBudget::unlimited();

        if(uploadNextMesh(packed, m_primitiveGeometry, upload, budget) != LoadState::Loaded)
            return {};

        Mesh mesh = makeMesh(upload.buffer, std::move(*upload.range), packed, materials);
        mesh.primitive = primitive;
        return m_primitives.emplace(primitive, m_assets.add(std::move(mesh))).first->second;
    }

    std::unique_ptr<ModelImporter> ModelLoader::startImport(const std::filesystem::path& path) const
    {
        return std::make_unique<ModelImporter>(m_threadPool, m_database, path.lexically_normal());
    }

    std::optional<ModelImport> ModelLoader::readImport(const std::filesystem::path& path)
    {
        assets::AssetMeta meta;

        if(!assets::loadAssetMeta(assets::getMetaPath(path), meta) || !load(path))
            return std::nullopt;

        const LoadedModel& loaded = m_models.at(path.lexically_normal());

        ModelImport result;
        result.settings = std::move(meta.importSettings);

        for(const ModelTextures::UsedMaterial& used : loaded.textures->getMaterials())
        {
            const assets::MaterialData& material = used.data;
            result.hasPackedSpecular |= material.hasPackedSpecular();

            ModelImport::MaterialGuess& guess = result.materials.emplace_back();
            guess.name = material.name;
            guess.alphaMode = loaded.textures->guessAlphaMode(material);
            guess.hasFile = used.hasFile;
        }

        std::vector<math::AABB> meshBounds;

        for(const MeshId id : loaded.model.meshes)
        {
            const Mesh* mesh = m_assets.get(id);
            result.meshes.push_back(mesh->name);
            meshBounds.push_back(mesh->bounds);

            for(const MeshSection& section : mesh->sections)
                result.triangleCount += section.indexCount / 3;
        }

        result.setBounds(loaded.model.instances, meshBounds);
        return result;
    }

    bool ModelLoader::unpackMaterials(const std::filesystem::path& path, const std::filesystem::path& folder, assets::ImportSettings& settings)
    {
        if(!load(path))
            return false;

        const std::filesystem::path key = path.lexically_normal();
        const ModelTextures& textures = *m_models.at(key).textures;

        assets::ImportSettings unpacked = settings;
        assets::CreatedFiles created;
        assets::MaterialUnpacker unpacker(m_database.getRoot(), key, folder, settings, created);

        const assets::MaterialPaths existing = findModelMaterials(m_database, key, settings);

        for(const auto& [name, path] : existing)
            unpacker.skip(path.file);

        for(const ModelTextures::UsedMaterial& material : textures.getMaterials())
        {
            if(existing.contains(material.data.name))
                continue;

            std::optional<assets::AssetReference> file = unpacker.unpack(material.data, textures.guessAlphaMode(material.data), textures.getSources());

            if(!file)
                return false;

            unpacked.materials[material.data.name].file = std::move(file);
        }

        created.keep();
        settings = std::move(unpacked);
        return true;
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

        m_farMaterials->reloadModel(key);

        if(findLoading(key) != m_loadingModels.end())
            load(key);

        const auto found = m_models.find(key);

        if(found == m_models.end())
            return true;

        LoadedModel& loaded = found->second;

        for(const MeshId mesh : loaded.model.meshes)
            m_assets.setSettings(mesh, settings.getMesh(m_assets.get(mesh)->name));

        loaded.textures->setMaterials(settings, assets::loadMaterials(findModelMaterials(m_database, key, settings)));
        reloadTextures(key, loaded);
        m_loadsOwnMaterials = true;
        return true;
    }

    void ModelLoader::reloadTexture(const std::filesystem::path& texture)
    {
        const std::optional<std::filesystem::path> path = m_database.findTexture(texture);

        if(!path)
            return;

        m_farMaterials->reloadTexture(*path);
        std::vector<std::filesystem::path> unfinished;

        for(const std::unique_ptr<LoadingModel>& loading : m_loadingModels)
        {
            if(loading->loaded.textures && loading->loaded.textures->uses(*path))
                unfinished.push_back(loading->path);
        }

        for(const std::filesystem::path& model : unfinished)
            load(model);

        for(auto& [model, loaded] : m_models)
        {
            if(loaded.textures->uses(*path))
                reloadTextures(model, loaded);
        }
    }

    std::optional<assets::TextureImport> ModelLoader::findTextureImport(const std::filesystem::path& texture) const
    {
        const std::optional<std::filesystem::path> path = m_database.findTexture(texture);

        if(!path)
            return std::nullopt;

        for(const auto& [model, loaded] : m_models)
        {
            if(std::optional<assets::TextureImport> import = loaded.textures->findImport(*path))
                return import;
        }

        return std::nullopt;
    }

    TextureId ModelLoader::findTexture(const std::filesystem::path& texture) const
    {
        const std::optional<std::filesystem::path> path = m_database.findTexture(texture);

        if(!path)
            return {};

        for(const auto& [model, loaded] : m_models)
        {
            if(const TextureId id = loaded.textures->findTexture(*path, loaded.model); id.valid())
                return id;
        }

        return {};
    }

    uint32_t ModelLoader::getLoadedSide(TextureId texture) const
    {
        return m_streamedTextures->getLoadedSide(texture);
    }

    uint64_t ModelLoader::findMeshBytes(assets::AssetId model) const
    {
        const LoadedModel* loaded = findLoaded(model);
        return loaded ? loaded->meshBytes : assets::ModelCache(m_database.getCacheDirectory()).findFileSize(model);
    }

    void ModelLoader::reloadMaterial(const std::filesystem::path& material)
    {
        const std::filesystem::path path = material.lexically_normal();
        m_farMaterials->reloadMaterial(path);

        const auto findSettings = [this, &path](const std::filesystem::path& model) -> std::optional<assets::ImportSettings>
        {
            assets::ImportSettings settings = readModelSettings(m_database, model);
            const bool isUsed = std::ranges::any_of(settings.materials, [&](const auto& used) { return used.second.file && m_database.findPath(*used.second.file) == path; });
            return isUsed ? std::optional(std::move(settings)) : std::nullopt;
        };

        std::vector<std::filesystem::path> unfinished;

        for(const std::unique_ptr<LoadingModel>& loading : m_loadingModels)
        {
            if(loading->isStarted() && findSettings(loading->path))
                unfinished.push_back(loading->path);
        }

        for(const std::filesystem::path& model : unfinished)
            load(model);

        for(auto& [model, loaded] : m_models)
        {
            const std::optional<assets::ImportSettings> settings = findSettings(model);

            if(!settings)
                continue;

            loaded.textures->setMaterials(*settings, assets::loadMaterials(findModelMaterials(m_database, model, *settings)));
            reloadTextures(model, loaded);
        }
    }

    void ModelLoader::setTextureQuality(DetailLevel quality)
    {
        if(quality == m_textureQuality)
            return;

        m_textureQuality = quality;
        const uint32_t largestSide = getLargestTextureSide(quality);

        m_streamedTextures->setMaximumSide(largestSide);
        m_farMaterials->setMaximumSize(largestSide);
        sharpenTextures();

        for(const std::unique_ptr<LoadingModel>& loading : m_loadingModels)
        {
            if(loading->loaded.textures)
                loading->loaded.textures->setMaximumSize(largestSide);
        }

        for(auto& [model, loaded] : m_models)
        {
            loaded.textures->setMaximumSize(largestSide);
            readMissingTextures(model, loaded);
        }
    }

    void ModelLoader::setTextureStreaming(const TextureStreamingSettings& settings)
    {
        if(m_streamedTextures->setSettings(settings))
            sharpenTextures();
    }

    void ModelLoader::sharpenTextures()
    {
        m_sharpensTextures = true;
        m_streamedTextures->restartSettling();
    }

    bool ModelLoader::isSharpening() const
    {
        return m_sharpensTextures;
    }

    const TextureStreamingStats& ModelLoader::getTextureStreamingStats() const
    {
        return m_streamedTextures->getStats();
    }

    void ModelLoader::reloadTextures(const std::filesystem::path& path, LoadedModel& loaded)
    {
        loaded.textures->applyTo(loaded.model);
        readMissingTextures(path, loaded);
    }

    void ModelLoader::readMissingTextures(const std::filesystem::path& path, LoadedModel& loaded)
    {
        const bool isListed = std::ranges::find(m_loadingTextures, path) != m_loadingTextures.end();

        if(isListed || loaded.textures->isComplete())
            return;

        loaded.hasRoom = true;
        m_loadingTextures.push_back(path);
    }

    void ModelLoader::update(const TextureNeeds& needs)
    {
        std::erase_if(m_cancelledReaders, [](const std::unique_ptr<ModelReader>& reader) { return reader->waitFor(std::chrono::milliseconds(0)); });
        removeLeaving(Clock::now() + k_removeTime);

        LoadBudget budget = LoadBudget::ofOneFrame(m_device.getUploadRoom());
        const bool wasBusy = isLoadingModels() || m_sharpensTextures || m_times;

        countFrame();
        updateTerrain(budget);
        loadNewParts(budget);
        updateFarWorld(budget);
        streamTextures(needs, budget);

        if(!wasBusy)
            return;

        if(m_loadingModels.empty())
            reportTextures();
        else
            reportModels();
    }

    void ModelLoader::updateTerrain(LoadBudget& budget)
    {
        m_terrainMeshes->update(m_openScenes);

        const assets::PackedMesh* packed = m_terrainMeshes->findFinished();

        if(!packed)
            return;

        if(!m_terrainUpload)
            m_terrainUpload.emplace().waiting = GeometrySize::of(*packed);

        const LoadState state = uploadNextMesh(*packed, m_terrainGeometry, *m_terrainUpload, budget);

        if(state == LoadState::Waiting)
            return;

        const std::array<MaterialId, 1> materials{m_terrainMeshes->getMaterial()};
        std::optional<Mesh> mesh;

        if(state == LoadState::Loaded)
            mesh = makeMesh(m_terrainUpload->buffer, std::move(*m_terrainUpload->range), *packed, materials);

        m_terrainUpload.reset();
        m_terrainMeshes->complete(std::move(mesh));
        m_terrainMeshes->update(m_openScenes);
    }

    void ModelLoader::updateFarWorld(LoadBudget& budget)
    {
        m_farMaterials->update(budget, m_loadingModels.empty() && m_loadingTextures.empty());
        m_farWorld->update();

        while(uploadFarMesh(budget) == LoadState::Loaded) { }
    }

    ModelLoader::LoadState ModelLoader::uploadFarMesh(LoadBudget& budget)
    {
        if(budget.isSpent())
            return LoadState::Waiting;

        if(!m_farUpload)
        {
            std::optional<FarWorld::Finished> finished = m_farWorld->takeFinished();

            if(!finished)
                return LoadState::Waiting;

            m_farUpload.emplace(std::move(*finished));
            m_farUpload->upload.waiting = GeometrySize::of(m_farUpload->finished.mesh);
            m_farUpload->upload.smallestBuffer = findFarBufferSize();
        }

        auto& [finished, upload] = *m_farUpload;
        const LoadState state = uploadNextMesh(finished.mesh, m_farGeometry, upload, budget);

        if(state == LoadState::Waiting)
            return state;

        std::optional<Mesh> mesh;

        if(state == LoadState::Loaded)
            mesh = makeMesh(upload.buffer, std::move(*upload.range), finished.mesh, finished.materials);

        m_farWorld->complete(finished, std::move(mesh));
        m_farUpload.reset();
        return LoadState::Loaded;
    }

    GeometrySize ModelLoader::findFarBufferSize() const
    {
        constexpr size_t k_cellsPerStep = 4;
        constexpr size_t k_maxSteps = 16;

        const size_t steps = std::clamp<size_t>(m_farWorld->getCellCount() / k_cellsPerStep, 1, k_maxSteps);
        return {.vertices = k_smallestBuffer.vertices * steps, .indexWords = k_smallestBuffer.indexWords * steps, .groups = k_smallestBuffer.groups * steps};
    }

    void ModelLoader::loadNewParts(LoadBudget& budget)
    {
        if(!isLoadingModels())
            return;

        sharpenTextures();
        loadModels(budget);

        const Clock::time_point addEnd = Clock::now() + k_addTime;
        addNewObjects(addEnd);
        placeMeshes(addEnd);
        loadOwnMaterials();
        reportMissingMeshes();

        while(!m_loadingTextures.empty() && !budget.isSpent())
        {
            if(!loadNextTexture(budget))
                break;
        }
    }

    void ModelLoader::streamTextures(const TextureNeeds& needs, LoadBudget& budget)
    {
        if(m_streamedTextures->wantsChoice(needs))
            m_streamedTextures->chooseLevels(needs, getFreeMemory());

        m_streamedTextures->update(budget);
        m_sharpensTextures = m_sharpensTextures && (isLoadingModels() || !m_streamedTextures->isSettled());
    }

    bool ModelLoader::isLoading() const
    {
        return isLoadingModels() || m_terrainMeshes->isBusy();
    }

    bool ModelLoader::isLoadingModels() const
    {
        return !m_loadingModels.empty() || !m_loadingTextures.empty() || isAdding() || m_loadsOwnMaterials || m_reportsMissing;
    }

    const LoadProgress& ModelLoader::getProgress() const
    {
        return m_progress;
    }

    std::unordered_map<std::filesystem::path, float> ModelLoader::getLoadingModels() const
    {
        std::unordered_map<std::filesystem::path, float> models;

        for(const std::unique_ptr<LoadingModel>& loading : m_loadingModels)
            models.emplace(loading->path, loading->getFraction());

        for(const std::filesystem::path& path : m_loadingTextures)
        {
            const ModelTextures& textures = *m_models.at(path).textures;
            const auto totalBytes = static_cast<double>(std::max<uint64_t>(textures.getTotalBytes(), 1));
            models.emplace(path, static_cast<float>(static_cast<double>(textures.getReadBytes()) / totalBytes));
        }

        return models;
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
        finishAdding();
        loadOwnMaterials();
        loadModels(budget);
        reportMissingMeshes();
    }

    void ModelLoader::finishLoading()
    {
        finishModels();
        LoadBudget budget = LoadBudget::unlimited();

        while(!m_loadingTextures.empty())
        {
            loadNextTexture(budget);
            reportTextures();
        }

        m_times.reset();
    }

    void ModelLoader::finishAdding()
    {
        addNewObjects(Clock::time_point::max());

        do
            placeMeshes(Clock::time_point::max());
        while(m_placesMeshes && m_loadingModels.empty());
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

            removeLater(loading->loaded.model, loading->loaded.meshBytes);
        }

        m_loadingModels.clear();
        m_newObjects.clear();
        m_places.clear();
        m_finishedModelBytes = 0;
        m_progress = {};
        m_placesMeshes = false;
        m_loadsOwnMaterials = false;
        m_reportsMissing = false;
    }

    void ModelLoader::countFrame()
    {
        const Clock::time_point now = Clock::now();

        if(!m_times)
        {
            if(isLoadingModels())
                m_times = LoadTimes{now, now};

            return;
        }

        m_times->longestFrame = std::max(m_times->longestFrame, now - m_times->lastFrame);
        m_times->lastFrame = now;
        ++m_times->frameCount;

        if(isLoadingModels() || m_sharpensTextures)
            return;

        VLX_INFO("Everything is loaded after {:.2f} s and {} frames, the longest frame took {:.1f} ms",
            std::chrono::duration<double>(now - m_times->start).count(), m_times->frameCount, std::chrono::duration<double, std::milli>(m_times->longestFrame).count());

        m_times.reset();
    }

    bool ModelLoader::loadNextTexture(LoadBudget& budget)
    {
        const std::filesystem::path path = m_loadingTextures.front();
        LoadedModel& loaded = m_models.at(path);
        ModelTextures& textures = *loaded.textures;

        if(!textures.hasTaken())
        {
            const std::optional<uint64_t> size = textures.takeNext(budget.isUnlimited());

            if(size && *size > 0 && loaded.hasRoom)
            {
                const bool hasRoom = makeRoom(*size, budget.isUnlimited());

                if(!m_models.contains(path))
                    return true;

                loaded.hasRoom = hasRoom;
            }
        }

        const bool hasTexture = textures.hasTaken();
        textures.uploadTaken(budget);
        textures.showArrived(loaded.model);

        if(textures.isComplete())
        {
            m_finishedTextureBytes += textures.getTotalBytes();
            textures.logResult(path);
            m_loadingTextures.pop_front();
            warnIfFull();
        }

        return hasTexture;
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
            reportSharpening();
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

    void ModelLoader::reportSharpening()
    {
        constexpr float k_unfinished = 0.99f;

        if(!m_sharpensTextures)
        {
            report(1.0f);
            return;
        }

        const TextureStreamingStats& stats = m_streamedTextures->getStats();

        if(stats.waiting == 0)
            return;

        m_progress.step = "Sharpening textures";
        report(std::min(static_cast<float>(static_cast<double>(stats.loadedBytes) / static_cast<double>(stats.wantedBytes)), k_unfinished));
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
        std::erase_if(m_newObjects, [this](const NewObjects& objects) { return std::ranges::find(m_openScenes, objects.scene) == m_openScenes.end(); });

        m_placesMeshes |= !m_places.empty();
        m_places.clear();
        m_failedModels.clear();
        m_reportedAssets.clear();
    }

    void ModelLoader::freeUnused()
    {
        makeRoom(0);
    }

    void ModelLoader::unloadAll()
    {
        const bool wasLoading = isLoadingModels();

        cancelLoading();
        m_loadingTextures.clear();
        m_leavingModels.clear();
        m_models.clear();
        m_primitives.clear();
        m_terrainMeshes->clear();
        m_terrainUpload.reset();
        m_farUpload.reset();
        m_farWorld->close();
        m_streamedTextures->clear();
        m_assets.clear();

        m_device.waitIdle();

        if(wasLoading)
            reportTextures();
    }

    FarWorld& ModelLoader::getFarWorld()
    {
        return *m_farWorld;
    }

    void ModelLoader::removeOutdatedImports()
    {
        std::unordered_set<assets::AssetId> existing;
        m_database.eachAsset([&existing](assets::AssetId id, const std::filesystem::path&) { existing.insert(id); });

        if(existing.empty())
            return;

        const assets::ModelCache models(m_database.getCacheDirectory());
        const assets::TextureCache textures(m_database.getCacheDirectory(), m_database.getRoot());
        const assets::PictureCache pictures(m_database.getCacheDirectory(), m_database.getRoot());
        const assets::ShaderCache shaders(m_database.getCacheDirectory());

        m_threadPool.submit([models, textures, pictures, shaders, cache = m_database.getCacheDirectory(), existing = std::move(existing)]
        {
            const size_t removed = models.removeOutdated(existing) + textures.removeOutdated() + pictures.removeOutdated() + shaders.removeOutdated() + ProbeFile::removeOutdated(cache, existing) + FarCache::removeOutdated(cache, existing);

            if(removed > 0)
                VLX_INFO("Import cache: removed {} files that nothing needs any more", removed);
        });
    }

    bool ModelLoader::fitsInMemory(uint64_t bytes, bool rightNow) const
    {
        return static_cast<int64_t>(bytes) <= getFreeMemory(rightNow);
    }

    int64_t ModelLoader::getFreeMemory(bool rightNow) const
    {
        constexpr double k_usableShare = 0.8;

        const gpu::MemoryStats stats = m_device.getMemoryStats();
        gpu::MemoryHeapStats memory;

        for(const gpu::MemoryHeapStats& heap : stats.heaps)
        {
            if(heap.deviceLocal && heap.size > memory.size)
                memory = heap;
        }

        uint64_t freeing = rightNow ? 0 : stats.freeingBytes;

        for(const LeavingModel& leaving : m_leavingModels)
            freeing += rightNow ? 0 : leaving.meshBytes;

        const auto usable = static_cast<uint64_t>(static_cast<double>(memory.budget) * k_usableShare);
        return static_cast<int64_t>(usable + memory.spare + freeing) - static_cast<int64_t>(memory.usage);
    }

    void ModelLoader::warnIfFull() const
    {
        if(!fitsInMemory(0))
            VLX_WARN("Video memory is running low, and every other loaded model is used by an open scene");
    }

    bool ModelLoader::makeRoom(uint64_t bytes, bool waits)
    {
        std::optional<UsedAssets> used;

        while(!fitsInMemory(bytes))
        {
            if(!used)
                used = findUsedAssets();

            const auto oldest = findOldestUnused(*used);

            if(oldest == m_models.end())
                return false;

            VLX_INFO("Video memory is running low, freed {}: no open scene uses it", core::toUtf8(oldest->first.filename()));

            LoadedModel& unused = oldest->second;
            removeLater(unused.model, unused.meshBytes);
            m_threadPool.submit([names = std::move(unused.meshesByName), instances = std::move(unused.model.instances)] {});

            std::erase(m_loadingTextures, oldest->first);
            m_models.erase(oldest);
        }

        if(waits && !fitsInMemory(bytes, true))
        {
            removeLeaving(Clock::time_point::max());
            m_device.waitIdle();
        }

        return true;
    }

    ModelLoader::UsedAssets ModelLoader::findUsedAssets() const
    {
        UsedAssets used;

        const auto addMaterial = [&](assets::AssetId file)
        {
            used.sources.insert(file);

            if(const MaterialId material = m_assets.findMaterial(file); material.valid())
                used.materials.insert(material.index);
        };

        for(const assets::AssetId file : m_keptFiles)
            addMaterial(file);

        for(Scene* scene : m_openScenes)
        {
            scene->each<components::StaticMesh>([&](Entity, const components::StaticMesh& staticMesh)
            {
                if(m_assets.get(staticMesh.mesh))
                    used.meshes.insert(staticMesh.mesh.index);
            });

            scene->each<components::MissingMesh>([&](Entity, const components::MissingMesh& missing) { used.sources.insert(missing.asset); });

            scene->each<components::OwnMaterials>([&](Entity, const components::OwnMaterials& materials)
            {
                for(const auto& [modelMaterial, file] : materials.getFiles())
                    addMaterial(file.asset);
            });

            scene->each<components::Decal>([&](Entity, const components::Decal& decal) { addMaterial(decal.material.asset); });
        }

        return used;
    }

    ModelLoader::LoadedModels::iterator ModelLoader::findOldestUnused(const UsedAssets& used)
    {
        auto oldest = m_models.end();

        for(auto entry = m_models.begin(); entry != m_models.end(); ++entry)
        {
            const std::optional<assets::AssetId> source = m_database.findId(entry->first);

            const bool isUsed = (source && used.sources.contains(*source))
                || std::ranges::any_of(m_newObjects, [&](const NewObjects& objects) { return objects.model == entry->first; })
                || std::ranges::any_of(entry->second.model.meshes, [&](MeshId mesh) { return used.meshes.contains(mesh.index); })
                || std::ranges::any_of(entry->second.model.materials, [&](MaterialId material) { return used.materials.contains(material.index); });

            if(!isUsed && (oldest == m_models.end() || entry->second.lastUse < oldest->second.lastUse))
                oldest = entry;
        }

        return oldest;
    }

    void ModelLoader::removeLater(Model& model, uint64_t meshBytes)
    {
        for(const MaterialId material : model.materials)
            m_assets.remove(material);

        for(const TextureId texture : model.textures)
            m_assets.remove(texture);

        if(!model.meshes.empty())
            m_leavingModels.push_back({std::move(model.meshes), meshBytes});
    }

    void ModelLoader::removeLeaving(Clock::time_point end)
    {
        for(size_t count = 1; !m_leavingModels.empty(); ++count)
        {
            std::vector<MeshId>& meshes = m_leavingModels.front().meshes;
            m_assets.remove(meshes.back());
            meshes.pop_back();

            if(meshes.empty())
                m_leavingModels.pop_front();

            if(count % k_meshesPerCheck == 0 && Clock::now() >= end)
                return;
        }
    }

    ModelLoader::LoadState ModelLoader::uploadNextMesh(const assets::PackedMesh& mesh, GeometryBuffers& buffers, MeshUpload& upload, LoadBudget& budget)
    {
        const uint64_t size = GeometrySize::of(mesh).getBytes();

        if(budget.isSpent())
            return LoadState::Waiting;

        if(!upload.range)
        {
            if(const LoadState state = reserveRange(mesh, buffers, upload, budget.isUnlimited()); state != LoadState::Loaded)
                return state;
        }

        while(upload.writtenBytes < size)
        {
            const uint64_t part = std::min(budget.getNextPart(), size - upload.writtenBytes);

            if(!upload.buffer->write(*upload.range, mesh, upload.writtenBytes, part))
            {
                VLX_ERROR("Failed to upload mesh {}", mesh.name);
                return LoadState::Failed;
            }

            budget.spend(part);
            upload.writtenBytes += part;

            if(upload.writtenBytes < size && budget.isSpent())
                return LoadState::Waiting;
        }

        upload.writtenBytes = 0;
        return LoadState::Loaded;
    }

    ModelLoader::LoadState ModelLoader::reserveRange(const assets::PackedMesh& mesh, GeometryBuffers& buffers, MeshUpload& upload, bool waits)
    {
        const GeometrySize size = GeometrySize::of(mesh);

        if(upload.buffer)
            upload.range = upload.buffer->allocate(size);

        if(!upload.range)
        {
            if(std::optional<GeometryPlace> place = findPlace(size, upload.waiting, buffers))
            {
                upload.buffer = std::move(place->buffer);
                upload.memory = {};
                upload.range = std::move(place->range);
            }
        }

        if(!upload.range)
        {
            if(!waits && !prepareGeometry(size, upload))
                return LoadState::Waiting;

            upload.buffer = createGeometry(size, upload);

            if(!upload.buffer)
                return LoadState::Failed;

            buffers.push_back(upload.buffer);
            upload.range = upload.buffer->allocate(size);
        }

        if(!upload.range)
        {
            VLX_ERROR("Mesh {} has no vertices or no triangles", mesh.name);
            return LoadState::Failed;
        }

        upload.waiting -= size;
        return LoadState::Loaded;
    }

    std::optional<ModelLoader::GeometryPlace> ModelLoader::findPlace(const GeometrySize& mesh, const GeometrySize& waiting, GeometryBuffers& buffers)
    {
        std::erase_if(buffers, [](const std::weak_ptr<GeometryBuffer>& buffer) { return buffer.expired(); });

        for(const std::weak_ptr<GeometryBuffer>& existing : buffers)
        {
            const std::shared_ptr<GeometryBuffer> buffer = existing.lock();

            if(!buffer || !buffer->hasRoom(waiting))
                continue;

            if(std::optional<GeometryRange> range = buffer->allocate(mesh))
                return GeometryPlace{buffer, std::move(*range)};
        }

        return std::nullopt;
    }

    GeometrySize ModelLoader::chooseBufferSize(const GeometrySize& mesh, const MeshUpload& upload)
    {
        GeometrySize size = upload.waiting.clamp(upload.smallestBuffer, k_maxGeometry);
        size.vertices = std::max(size.vertices, mesh.vertices);
        size.indexWords = std::max(size.indexWords, mesh.indexWords);
        size.groups = std::max(size.groups, mesh.groups);
        return size;
    }

    bool ModelLoader::prepareGeometry(const GeometrySize& mesh, MeshUpload& upload)
    {
        if(!upload.memory.valid())
        {
            if(std::ranges::any_of(m_loadingModels, [](const std::unique_ptr<LoadingModel>& loading) { return loading->upload.memory.valid(); }))
                return false;

            const GeometrySize size = chooseBufferSize(mesh, upload);
            makeRoom(size.getBytes());
            upload.memory = m_threadPool.submit([&device = m_device, size] { return GeometryMemory::create(device, size); });
        }

        return upload.memory.wait_for(std::chrono::seconds(0)) == std::future_status::ready;
    }

    std::shared_ptr<GeometryBuffer> ModelLoader::createGeometry(const GeometrySize& mesh, MeshUpload& upload)
    {
        std::future<GeometryMemory> prepared = std::move(upload.memory);

        if(prepared.valid() && prepared.wait_for(std::chrono::seconds(0)) == std::future_status::ready)
            return GeometryBuffer::create(m_device, prepared.get());

        const GeometrySize size = chooseBufferSize(mesh, upload);
        makeRoom(size.getBytes(), true);
        return GeometryBuffer::create(m_device, size);
    }
} //namespace vlx::engine
