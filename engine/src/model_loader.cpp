#include "engine/model_loader.hpp"

#include "engine/components/missing_mesh.hpp"
#include "engine/components/static_mesh.hpp"
#include "engine/primitives.hpp"
#include "engine/scene.hpp"
#include "engine/upload.hpp"

#include "assets/mesh_optimizer.hpp"
#include "assets/model_cache.hpp"
#include "assets/shared_corners.hpp"
#include "assets/texture_cache.hpp"
#include "model_textures.hpp"

#include "vellumix/core/log.hpp"
#include "vellumix/core/path.hpp"

#include <algorithm>
#include <array>
#include <chrono>
#include <format>
#include <future>
#include <optional>
#include <string>
#include <unordered_set>
#include <utility>

namespace vlx::engine
{
    namespace
    {
        constexpr GeometrySize k_minGeometry{.vertices = 64 * 1024, .indices = 256 * 1024, .groups = 2 * 1024};
        constexpr GeometrySize k_maxGeometry{.vertices = 8 * 1024 * 1024, .indices = 64 * 1024 * 1024, .groups = 512 * 1024};

        template<typename T>
        void makeNamesUnique(std::vector<T>& items)
        {
            std::unordered_set<std::string> names;

            for(T& item : items)
            {
                const std::string original = item.name;

                for(int number = 2; !names.insert(item.name).second; ++number)
                    item.name = std::format("{}#{}", original, number);
            }
        }
    } //namespace

    ModelLoader::ModelLoader(gpu::Device& device, AssetStore& assets, const assets::AssetDatabase& database, core::ThreadPool& threadPool) : m_device(device), m_assets(assets), m_database(database), m_threadPool(threadPool)
    {

    }

    ModelLoader::~ModelLoader() = default;

    const Model* ModelLoader::load(const std::filesystem::path& path)
    {
        startProgress(LoadProgress::Phase::Scene);

        const Model* model = loadFile(path);

        report(1.0f);
        return model;
    }

    const Model* ModelLoader::load(assets::AssetId id)
    {
        return load(std::span(&id, 1)).front();
    }

    std::vector<const Model*> ModelLoader::load(std::span<const assets::AssetId> ids)
    {
        struct WantedModel
        {
            std::optional<std::filesystem::path> path;
            uint64_t bytes{0};
        };

        std::vector<WantedModel> wanted;
        wanted.reserve(ids.size());

        uint64_t totalBytes = 0;

        for(const assets::AssetId id : ids)
        {
            WantedModel& model = wanted.emplace_back();
            model.path = m_database.findPath(id);

            if(!model.path)
                continue;

            if(const std::optional<assets::FileStamp> stamp = assets::readFileStamp(*model.path))
                model.bytes = stamp->size;

            totalBytes += model.bytes;
        }

        startProgress(LoadProgress::Phase::Scene);

        for(const WantedModel& model : wanted)
        {
            m_modelShare = totalBytes > 0 ? static_cast<float>(static_cast<double>(model.bytes) / static_cast<double>(totalBytes)) : 0.0f;

            if(model.path)
                loadFile(*model.path);

            m_modelStart += m_modelShare;
        }

        report(1.0f);

        std::vector<const Model*> models;
        models.reserve(wanted.size());

        for(const WantedModel& model : wanted)
        {
            const auto found = model.path ? m_models.find(model.path->lexically_normal()) : m_models.end();
            models.push_back(found != m_models.end() ? &found->second.model : nullptr);
        }

        return models;
    }

    const Model* ModelLoader::loadFile(const std::filesystem::path& path)
    {
        const std::filesystem::path key = path.lexically_normal();
        auto found = m_models.find(key);

        if(found == m_models.end())
        {
            LoadedModel loaded;

            if(!upload(key, loaded))
            {
                remove(loaded.model);
                return nullptr;
            }

            if(loaded.textures->isComplete())
                warnIfFull();
            else
                m_loading.push_back(key);

            found = m_models.emplace(key, std::move(loaded)).first;
        }

        found->second.lastUse = ++m_useCounter;
        return &found->second.model;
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

        assets::MeshOptimizer optimizer(data);
        optimizer.addLevels();
        optimizer.reorder();

        const std::array<MaterialId, 1> materials{m_assets.add(std::move(material))};
        std::vector<Mesh> meshes;

        if(!uploadMeshes(std::span(&data, 1), materials, m_primitiveGeometry, meshes))
            return {};

        meshes.front().primitive = primitive;
        return m_primitives.emplace(primitive, m_assets.add(std::move(meshes.front()))).first->second;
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

        const auto found = m_models.find(key);

        if(found == m_models.end())
            return true;

        LoadedModel& loaded = found->second;

        for(const MeshId mesh : loaded.model.meshes)
            m_assets.setDetail(mesh, settings.getMesh(m_assets.get(mesh)->name).detail);

        const bool wasLoading = !loaded.textures->isComplete();
        loaded.textures->changeSettings(settings, loaded.model);

        if(!wasLoading && !loaded.textures->isComplete())
        {
            if(!isLoading())
                startProgress(LoadProgress::Phase::Textures);

            loaded.hasRoom = true;
            m_loading.push_back(key);
        }

        return true;
    }

    void ModelLoader::update()
    {
        constexpr std::chrono::milliseconds k_loadTime{4};
        constexpr uint64_t k_loadBytes = 16 * 1024 * 1024;

        if(!isLoading())
            return;

        const auto deadline = std::chrono::steady_clock::now() + k_loadTime;
        uint64_t loadedBytes = 0;

        while(isLoading() && loadedBytes < k_loadBytes && std::chrono::steady_clock::now() < deadline)
        {
            const std::optional<uint64_t> size = loadNextTexture(false);

            if(!size)
                break;

            loadedBytes += *size;
        }

        reportTextures();
    }

    bool ModelLoader::isLoading() const
    {
        return !m_loading.empty();
    }

    bool ModelLoader::hasMissingTextures() const
    {
        return std::ranges::any_of(m_loading, [this](const std::filesystem::path& path)
        {
            const LoadedModel& loaded = m_models.at(path);
            return loaded.textures->hasMissing(loaded.model);
        });
    }

    void ModelLoader::finishLoading()
    {
        while(isLoading())
        {
            loadNextTexture(true);
            reportTextures();
        }
    }

    std::optional<uint64_t> ModelLoader::loadNextTexture(bool wait)
    {
        const std::filesystem::path path = m_loading.front();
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
            m_loading.pop_front();
            warnIfFull();
        }

        return size;
    }

    void ModelLoader::startProgress(LoadProgress::Phase phase)
    {
        m_progress = {phase, {}, 0.0f};
        m_modelStart = 0.0f;
        m_modelShare = 1.0f;
    }

    void ModelLoader::reportStep(std::string step, float modelFraction)
    {
        m_progress.step = std::move(step);
        reportModel(modelFraction);
    }

    void ModelLoader::reportModel(float fraction)
    {
        report(m_modelStart + m_modelShare * fraction);
    }

    void ModelLoader::reportTextures()
    {
        if(m_progress.phase != LoadProgress::Phase::Textures)
            startProgress(LoadProgress::Phase::Textures);

        if(!isLoading())
        {
            m_finishedTextureBytes = 0;
            report(1.0f);
            return;
        }

        uint64_t totalBytes = m_finishedTextureBytes;
        uint64_t readBytes = m_finishedTextureBytes;

        for(const std::filesystem::path& path : m_loading)
        {
            const ModelTextures& textures = *m_models.at(path).textures;
            totalBytes += textures.getTotalBytes();
            readBytes += textures.getReadBytes();
        }

        m_progress.step = "Textures of " + core::toUtf8(m_loading.front().stem());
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

        m_loading.clear();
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
            std::erase(m_loading, oldest->first);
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

    MeshId ModelLoader::findMesh(const Model& model, std::string_view name) const
    {
        for(const MeshId id : model.meshes)
        {
            const Mesh* mesh = m_assets.get(id);

            if(mesh && mesh->name == name)
                return id;
        }

        return {};
    }

    std::vector<std::vector<uint32_t>> ModelLoader::findSharedCorners(const assets::ModelData& model)
    {
        std::vector<std::future<std::vector<assets::OpenCorner>>> searching;
        searching.reserve(model.meshes.size());

        for(const assets::MeshData& mesh : model.meshes)
            searching.push_back(m_threadPool.submit([&mesh] { return assets::findOpenCorners(mesh); }));

        std::vector<std::vector<assets::OpenCorner>> openCorners;
        openCorners.reserve(searching.size());

        for(std::future<std::vector<assets::OpenCorner>>& search : searching)
            openCorners.push_back(search.get());

        return assets::findSharedCorners(model, openCorners);
    }

    std::vector<std::future<ModelLoader::PreparedMesh>> ModelLoader::prepareMeshes(assets::ModelData& model)
    {
        std::vector<std::vector<uint32_t>> sharedCorners = findSharedCorners(model);

        std::vector<std::future<PreparedMesh>> preparing;
        preparing.reserve(model.meshes.size());

        for(size_t i = 0; i < model.meshes.size(); ++i)
        {
            preparing.push_back(m_threadPool.submit([mesh = std::move(model.meshes[i]), corners = std::move(sharedCorners[i])]() mutable
            {
                PreparedMesh prepared;
                prepared.mesh = std::move(mesh);

                assets::MeshOptimizer optimizer(prepared.mesh);
                optimizer.addLevels(corners);
                prepared.keptSurface = optimizer.getKeptSurface();
                optimizer.reorder();
                return prepared;
            }));
        }

        return preparing;
    }

    std::vector<assets::MeshData> ModelLoader::collectMeshes(std::vector<std::future<PreparedMesh>> preparing, const std::filesystem::path& path, const assets::ImportSettings& settings, const std::function<void(float)>& onCollected) const
    {
        constexpr float k_minKeptSurface = 0.6f;
        constexpr size_t k_maxNames = 5;

        std::vector<assets::MeshData> meshes;
        meshes.reserve(preparing.size());

        std::string names;
        size_t thinned = 0;

        for(std::future<PreparedMesh>& future : preparing)
        {
            PreparedMesh prepared = future.get();
            const bool usesLevels = settings.getMesh(prepared.mesh.name).detail != DetailLevel::Full;

            if(usesLevels && prepared.keptSurface < k_minKeptSurface && ++thinned <= k_maxNames)
                names += std::format("{}{} ({:.0f}%)", names.empty() ? "" : ", ", prepared.mesh.name, prepared.keptSurface * 100.0f);

            meshes.push_back(std::move(prepared.mesh));
            onCollected(static_cast<float>(meshes.size()) / static_cast<float>(preparing.size()));
        }

        if(thinned > 0)
            VLX_WARN("Meshes of {} that keep little of their surface when they are far away ({}): {}{}. Set their detail to Full in the import settings to always draw them in full",
                core::toUtf8(path.filename()), thinned, names, thinned > k_maxNames ? ", ..." : "");

        return meshes;
    }

    bool ModelLoader::upload(const std::filesystem::path& path, LoadedModel& out)
    {
        constexpr float k_readShare = 0.5f;
        constexpr float k_uploadStart = 0.8f;

        const std::string name = core::toUtf8(path.stem());
        const assets::AssetId source = m_database.findId(path).value_or(assets::AssetId{});
        assets::AssetMeta meta;

        if(source.isValid())
            assets::loadAssetMeta(assets::getMetaPath(path), meta);
        else
            VLX_WARN("{} is not a project asset, scenes can not save its meshes", core::toUtf8(path));

        const assets::ModelCache cache(m_database.getCacheDirectory());
        const std::optional<assets::ModelCacheKey> cacheKey = assets::ModelCache::makeKey(source, path);

        assets::ModelData model;
        std::vector<std::future<PreparedMesh>> preparing;

        reportStep("Loading " + name, 0.0f);

        const bool cached = cacheKey && cache.load(*cacheKey, path, model, [this](float fraction) { reportModel(fraction * k_uploadStart); });

        if(!cached)
        {
            reportStep("Importing " + name, 0.0f);

            if(!assets::loadModel(path, model, [this](float fraction) { reportModel(fraction * k_readShare); }))
                return false;

            reportStep("Making detail levels of " + name, k_readShare);
            makeNamesUnique(model.meshes);
            makeNamesUnique(model.materialsData);
            preparing = prepareMeshes(model);
        }

        const assets::TextureCache textureCache(m_database.getCacheDirectory(), m_database.getRoot());
        auto textures = std::make_unique<ModelTextures>(m_device, m_assets, m_threadPool, textureCache, model, meta.importSettings);

        if(m_loading.empty())
            textures->startReading();

        const auto waitStart = std::chrono::steady_clock::now();

        if(!cached)
            model.meshes = collectMeshes(std::move(preparing), path, meta.importSettings, [this](float fraction) { reportModel(k_readShare + (k_uploadStart - k_readShare) * fraction); });

        const auto uploadStart = std::chrono::steady_clock::now();
        const double waitMs = std::chrono::duration<double, std::milli>(uploadStart - waitStart).count();

        reportStep("Loading " + name, k_uploadStart);
        textures->addSmallVersions(out.model);
        out.textures = std::move(textures);

        uint64_t levelIndices = 0;
        uint64_t triangleGroups = 0;

        for(const assets::MeshData& mesh : model.meshes)
        {
            triangleGroups += mesh.groups.size();

            for(const assets::MeshPart& part : mesh.parts)
            {
                for(const assets::MeshLevel& level : part.levels)
                    levelIndices += level.indexCount;
            }
        }

        std::vector<Mesh> meshes;

        if(!uploadMeshes(model.meshes, out.model.materials, m_modelGeometry, meshes))
        {
            VLX_ERROR("Failed to import {}", core::toUtf8(path));
            return false;
        }

        out.model.meshes.reserve(meshes.size());

        for(Mesh& mesh : meshes)
        {
            mesh.source = source;
            mesh.detail = meta.importSettings.getMesh(mesh.name).detail;
            out.model.meshes.push_back(m_assets.add(std::move(mesh)));
        }

        const double uploadMs = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - uploadStart).count();

        VLX_INFO("Loaded {} from {}: {} meshes, {} instances, {} tris, load {:.1f} ms, upload {:.1f} ms",
            core::toUtf8(path.filename()), cached ? "the import cache" : "its source", model.meshes.size(), model.instances.size(), model.getTriangleCount(), model.loadMs, uploadMs);
        VLX_INFO("Detail levels: {:.1f} MB of indices, {} triangle groups ({:.1f} MB), waited {:.1f} ms for them",
            levelIndices * sizeof(uint32_t) / (1024.0 * 1024.0), triangleGroups, triangleGroups * sizeof(assets::TriangleGroup) / (1024.0 * 1024.0), waitMs);
        VLX_INFO("Asset store: {} meshes, {} materials, {} textures", m_assets.getMeshCount(), m_assets.getMaterialCount(), m_assets.getTextureCount());

        out.model.instances = model.instances;

        if(cacheKey && !cached)
            m_threadPool.submit([cache, key = *cacheKey, path, model = std::move(model)] { cache.save(key, path, model); });

        return true;
    }

    bool ModelLoader::uploadMeshes(std::span<const assets::MeshData> meshes, std::span<const MaterialId> materials, GeometryBuffers& buffers, std::vector<Mesh>& out)
    {
        GeometrySize waiting;

        for(const assets::MeshData& mesh : meshes)
            waiting += GeometrySize::of(mesh);

        out.reserve(meshes.size());

        std::shared_ptr<GeometryBuffer> buffer;

        for(const assets::MeshData& mesh : meshes)
        {
            std::optional<GeometryRange> range;

            if(buffer)
                range = buffer->allocate(GeometrySize::of(mesh));

            if(!range)
            {
                std::optional<GeometryPlace> place = findPlace(mesh, waiting, buffers);

                if(!place)
                    return false;

                buffer = std::move(place->buffer);
                range = std::move(place->range);
            }

            if(!uploadMesh(buffer, std::move(*range), mesh, materials, out.emplace_back()))
                return false;

            waiting -= GeometrySize::of(mesh);
        }

        return true;
    }

    std::optional<ModelLoader::GeometryPlace> ModelLoader::findPlace(const assets::MeshData& mesh, const GeometrySize& waiting, GeometryBuffers& buffers)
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
        room.indices = std::max(room.indices, size.indices);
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
