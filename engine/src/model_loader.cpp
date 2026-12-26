#include "engine/model_loader.hpp"

#include "engine/assets/texture_data.hpp"
#include "engine/components/missing_mesh.hpp"
#include "engine/components/static_mesh.hpp"
#include "engine/primitives.hpp"
#include "engine/scene.hpp"
#include "engine/upload.hpp"

#include "assets/mesh_optimizer.hpp"
#include "assets/model_cache.hpp"
#include "assets/shared_corners.hpp"
#include "assets/texture_cache.hpp"
#include "assets/texture_compressor.hpp"

#include "vellumix/core/log.hpp"
#include "vellumix/core/path.hpp"

#include <algorithm>
#include <array>
#include <chrono>
#include <deque>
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
        constexpr size_t k_minGeometryVertices = 64 * 1024;
        constexpr size_t k_minGeometryIndices = 256 * 1024;
        constexpr size_t k_maxGeometryVertices = 8 * 1024 * 1024;
        constexpr size_t k_maxGeometryIndices = 64 * 1024 * 1024;

        void makeNamesUnique(std::vector<assets::MeshData>& meshes)
        {
            std::unordered_set<std::string> names;

            for(assets::MeshData& mesh : meshes)
            {
                const std::string original = mesh.name;

                for(int number = 2; !names.insert(mesh.name).second; ++number)
                    mesh.name = std::format("{}#{}", original, number);
            }
        }

        uint32_t findOrmTexture(const assets::MaterialData& material)
        {
            constexpr uint32_t none = assets::MaterialData::k_noTexture;

            const bool hasMetallic = material.metallicTexture != none;
            const bool hasRoughness = material.roughnessTexture != none;

            if(hasMetallic && hasRoughness)
                return material.metallicTexture == material.roughnessTexture ? material.roughnessTexture : none;

            if(hasMetallic || hasRoughness)
                return none;

            return material.specularTexture;
        }
    } //namespace

    ModelLoader::ModelLoader(gpu::Device& device, AssetStore& assets, const assets::AssetDatabase& database, core::ThreadPool& threadPool) : m_device(device), m_assets(assets), m_database(database), m_threadPool(threadPool)
    {

    }

    const Model* ModelLoader::load(const std::filesystem::path& path)
    {
        const std::filesystem::path key = path.lexically_normal();
        auto found = m_models.find(key);

        if(found == m_models.end())
        {
            LoadedModel loaded;

            if(!upload(key, loaded.model))
            {
                remove(loaded.model);
                return nullptr;
            }

            if(!fitsInMemory(0))
                VLX_WARN("Video memory is running low, and every other loaded model is used by an open scene");

            found = m_models.emplace(key, std::move(loaded)).first;
        }

        found->second.lastUse = ++m_useCounter;
        return &found->second.model;
    }

    const Model* ModelLoader::load(assets::AssetId id)
    {
        const std::optional<std::filesystem::path> path = m_database.findPath(id);

        return path ? load(*path) : nullptr;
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
        m_models.clear();
        m_primitives.clear();
        m_assets.clear();

        m_device.waitIdle();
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

    bool ModelLoader::makeRoom(uint64_t bytes)
    {
        while(!fitsInMemory(bytes))
        {
            const auto oldest = findOldestUnused();

            if(oldest == m_models.end())
                return false;

            VLX_INFO("Video memory is running low, freed {}: no open scene uses it", core::toUtf8(oldest->first.filename()));

            remove(oldest->second.model);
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

    std::vector<std::future<ModelLoader::PreparedMesh>> ModelLoader::prepareMeshes(assets::ModelData& model, const assets::AssetMeta& meta)
    {
        std::vector<std::vector<uint32_t>> sharedCorners = findSharedCorners(model);

        std::vector<std::future<PreparedMesh>> preparing;
        preparing.reserve(model.meshes.size());

        for(size_t i = 0; i < model.meshes.size(); ++i)
        {
            assets::MeshData& mesh = model.meshes[i];

            const auto settings = meta.meshes.find(mesh.name);
            const bool addLevels = settings == meta.meshes.end() || settings->second.detailLevels == assets::DetailLevels::Automatic;

            preparing.push_back(m_threadPool.submit([mesh = std::move(mesh), corners = std::move(sharedCorners[i]), addLevels]() mutable
            {
                PreparedMesh prepared;
                prepared.mesh = std::move(mesh);

                assets::MeshOptimizer optimizer(prepared.mesh);

                if(addLevels)
                {
                    optimizer.addLevels(corners);
                    prepared.keptSurface = optimizer.getKeptSurface();
                }

                optimizer.reorder();
                return prepared;
            }));
        }

        return preparing;
    }

    std::vector<assets::MeshData> ModelLoader::collectMeshes(std::vector<std::future<PreparedMesh>> preparing, const std::filesystem::path& path) const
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

            if(prepared.keptSurface < k_minKeptSurface && ++thinned <= k_maxNames)
                names += std::format("{}{} ({:.0f}%)", names.empty() ? "" : ", ", prepared.mesh.name, prepared.keptSurface * 100.0f);

            meshes.push_back(std::move(prepared.mesh));
        }

        if(thinned > 0)
            VLX_WARN("Meshes of {} that keep little of their surface when they are far away ({}): {}{}. Set \"detailLevels\": \"off\" for them in the .vlxmeta file to always draw them in full",
                core::toUtf8(path.filename()), thinned, names, thinned > k_maxNames ? ", ..." : "");

        return meshes;
    }

    std::vector<std::optional<assets::TextureImport>> ModelLoader::findTextureImports(const assets::ModelData& model)
    {
        std::vector<std::optional<assets::TextureImport>> imports(model.texturesData.size());

        const auto use = [&imports](uint32_t texture, const assets::TextureImport& wanted)
        {
            if(texture >= imports.size())
                return;

            std::optional<assets::TextureImport>& import = imports[texture];

            if(!import || import->kind < wanted.kind)
                import = wanted;
        };

        for(const assets::MaterialData& material : model.materialsData)
        {
            if(material.alphaMode == assets::AlphaMode::Mask)
                use(material.baseColorTexture, {assets::TextureKind::Cutout, material.alphaCutoff});
            else
                use(material.baseColorTexture, {assets::TextureKind::Color});

            use(material.emissiveTexture, {assets::TextureKind::Color});
            use(material.normalTexture, {assets::TextureKind::Normal});
            use(findOrmTexture(material), {assets::TextureKind::Data});
        }

        return imports;
    }

    std::optional<ModelLoader::ImportedTexture> ModelLoader::importTexture(const assets::TextureCache& cache, const std::filesystem::path& path, const assets::TextureImport& settings)
    {
        const std::optional<assets::TextureCacheKey> key = cache.makeKey(path, settings);
        ImportedTexture imported;

        if(key && cache.load(*key, imported.data))
        {
            imported.cached = true;
            return imported;
        }

        if(!assets::loadTexture(path, imported.data))
            return std::nullopt;

        if(imported.data.format != gpu::Format::RGBA8Unorm)
            return imported;

        imported.data = assets::TextureCompressor(settings).compress(imported.data);

        if(key)
            cache.save(*key, imported.data);

        return imported;
    }

    bool ModelLoader::upload(const std::filesystem::path& path, Model& out)
    {
        const assets::AssetId source = m_database.findId(path).value_or(assets::AssetId{});
        assets::AssetMeta meta;

        if(source.isValid())
            assets::loadAssetMeta(assets::getMetaPath(path), meta);
        else
            VLX_WARN("{} is not a project asset, scenes can not save its meshes", core::toUtf8(path));

        const assets::ModelCache cache(m_database.getCacheDirectory());
        const std::optional<assets::ModelCacheKey> cacheKey = assets::ModelCache::makeKey(source, path, meta);

        assets::ModelData model;
        std::vector<std::future<PreparedMesh>> preparing;

        const bool cached = cacheKey && cache.load(*cacheKey, path, model);

        if(!cached)
        {
            if(!assets::loadModel(path, model))
                return false;

            makeNamesUnique(model.meshes);
            preparing = prepareMeshes(model, meta);
        }

        const auto textureStart = std::chrono::steady_clock::now();

        const size_t textureCount = model.texturesData.size();
        std::vector<bool> hasAlpha(textureCount, false);
        bool hasRoom = true;

        out.textures.resize(textureCount);

        const assets::TextureCache textureCache(m_database.getCacheDirectory(), m_database.getRoot());
        const std::vector<std::optional<assets::TextureImport>> textureImports = findTextureImports(model);

        size_t loadedTextures = 0;
        size_t cachedTextures = 0;
        uint64_t textureBytes = 0;

        struct ImportingTexture
        {
            size_t index{0};
            std::future<std::optional<ImportedTexture>> texture;
        };

        std::deque<ImportingTexture> importing;
        size_t nextTexture = 0;

        const auto fillQueue = [&]
        {
            for(; nextTexture < textureCount && importing.size() < m_threadPool.getThreadCount(); ++nextTexture)
            {
                if(!textureImports[nextTexture])
                    continue;

                auto texture = m_threadPool.submit([textureCache, path = model.texturesData[nextTexture].path, settings = *textureImports[nextTexture]]
                {
                    return importTexture(textureCache, path, settings);
                });

                importing.push_back({nextTexture, std::move(texture)});
            }
        };

        fillQueue();

        while(!importing.empty())
        {
            const size_t index = importing.front().index;
            const std::optional<ImportedTexture> imported = importing.front().texture.get();

            importing.pop_front();
            fillQueue();

            if(!imported)
                continue;

            const assets::TextureData& data = imported->data;
            const assets::TextureRef& ref = model.texturesData[index];

            hasRoom = hasRoom && makeRoom(data.bytes.size());
            auto texture = uploadTexture(m_device, data, ref.srgb);

            if(!texture)
            {
                VLX_ERROR("Failed to upload texture {}", core::toUtf8(ref.path));
                continue;
            }

            out.textures[index] = m_assets.add(std::move(texture));
            hasAlpha[index] = data.format == gpu::Format::BC3Unorm;
            textureBytes += data.bytes.size();
            cachedTextures += imported->cached;
            ++loadedTextures;
        }

        const double textureMs = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - textureStart).count();

        out.materials.reserve(model.materialsData.size());

        for(const assets::MaterialData& materialData : model.materialsData)
        {
            Material material;
            material.name = materialData.name;
            material.baseColorFactor = materialData.baseColor;
            material.doubleSided = materialData.doubleSided;
            material.transparent = materialData.transparent;
            material.alphaMode = materialData.alphaMode;
            material.alphaCutoff = materialData.alphaCutoff;

            if(materialData.baseColorTexture < textureCount)
            {
                material.baseColor = out.textures[materialData.baseColorTexture];

                if(hasAlpha[materialData.baseColorTexture])
                    material.alphaMode = assets::AlphaMode::Mask;
            }

            if(materialData.normalTexture < textureCount)
                material.normal = out.textures[materialData.normalTexture];

            if(materialData.emissiveTexture < textureCount)
                material.emissive = out.textures[materialData.emissiveTexture];

            if(material.emissive.valid() || materialData.emissiveTexture == assets::MaterialData::k_noTexture)
                material.emissiveColor = materialData.emissive;

            const uint32_t orm = findOrmTexture(materialData);

            if(orm < textureCount)
            {
                material.orm = out.textures[orm];
                material.metallic = 1.0f;
                material.roughness = 1.0f;
                material.occlusionStrength = materialData.occlusionTexture == orm ? 1.0f : 0.0f;
            }
            else
            {
                material.metallic = materialData.metallicTexture != assets::MaterialData::k_noTexture ? 0.0f : materialData.metallic;
                material.roughness = materialData.roughnessTexture != assets::MaterialData::k_noTexture ? 0.5f : materialData.roughness;
            }

            out.materials.push_back(m_assets.add(std::move(material)));
        }

        const auto waitStart = std::chrono::steady_clock::now();

        if(!cached)
            model.meshes = collectMeshes(std::move(preparing), path);

        const auto uploadStart = std::chrono::steady_clock::now();
        const double waitMs = std::chrono::duration<double, std::milli>(uploadStart - waitStart).count();

        uint64_t levelIndices = 0;

        for(const assets::MeshData& mesh : model.meshes)
        {
            for(const assets::MeshPart& part : mesh.parts)
            {
                for(const assets::MeshLevel& level : part.levels)
                    levelIndices += level.indexCount;
            }
        }

        std::vector<Mesh> meshes;

        if(!uploadMeshes(model.meshes, out.materials, m_modelGeometry, meshes))
        {
            VLX_ERROR("Failed to import {}", core::toUtf8(path));
            return false;
        }

        out.meshes.reserve(meshes.size());

        for(Mesh& mesh : meshes)
        {
            mesh.source = source;
            out.meshes.push_back(m_assets.add(std::move(mesh)));
        }

        const double uploadMs = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - uploadStart).count();

        VLX_INFO("Loaded {} from {}: {} meshes, {} instances, {} tris, load {:.1f} ms, upload {:.1f} ms",
            core::toUtf8(path.filename()), cached ? "the import cache" : "its source", model.meshes.size(), model.instances.size(), model.getTriangleCount(), model.loadMs, uploadMs);
        VLX_INFO("Detail levels: {:.1f} MB of indices, waited {:.1f} ms after the textures", levelIndices * sizeof(uint32_t) / (1024.0 * 1024.0), waitMs);
        VLX_INFO("Textures: {} loaded ({} from the import cache), {:.1f} MB, {:.1f} ms", loadedTextures, cachedTextures, textureBytes / (1024.0 * 1024.0), textureMs);
        VLX_INFO("Asset store: {} meshes, {} materials, {} textures", m_assets.getMeshCount(), m_assets.getMaterialCount(), m_assets.getTextureCount());

        out.instances = model.instances;

        if(cacheKey && !cached)
            m_threadPool.submit([cache, key = *cacheKey, path, model = std::move(model)] { cache.save(key, path, model); });

        return true;
    }

    bool ModelLoader::uploadMeshes(std::span<const assets::MeshData> meshes, std::span<const MaterialId> materials, GeometryBuffers& buffers, std::vector<Mesh>& out)
    {
        size_t vertexCount = 0;
        size_t indexCount = 0;

        for(const assets::MeshData& mesh : meshes)
        {
            vertexCount += mesh.vertices.size();
            indexCount += mesh.indices.size();
        }

        out.reserve(meshes.size());

        std::shared_ptr<GeometryBuffer> buffer;

        for(const assets::MeshData& mesh : meshes)
        {
            std::optional<GeometryRange> range;

            if(buffer)
                range = buffer->allocate(mesh.vertices.size(), mesh.indices.size());

            if(!range)
            {
                std::optional<GeometryPlace> place = findPlace(mesh, vertexCount, indexCount, buffers);

                if(!place)
                    return false;

                buffer = std::move(place->buffer);
                range = std::move(place->range);
            }

            if(!uploadMesh(buffer, std::move(*range), mesh, materials, out.emplace_back()))
                return false;

            vertexCount -= mesh.vertices.size();
            indexCount -= mesh.indices.size();
        }

        return true;
    }

    std::optional<ModelLoader::GeometryPlace> ModelLoader::findPlace(const assets::MeshData& mesh, size_t vertexCount, size_t indexCount, GeometryBuffers& buffers)
    {
        std::erase_if(buffers, [](const std::weak_ptr<GeometryBuffer>& buffer) { return buffer.expired(); });

        for(const std::weak_ptr<GeometryBuffer>& existing : buffers)
        {
            const std::shared_ptr<GeometryBuffer> buffer = existing.lock();

            if(!buffer || !buffer->hasRoom(vertexCount, indexCount))
                continue;

            if(std::optional<GeometryRange> range = buffer->allocate(mesh.vertices.size(), mesh.indices.size()))
                return GeometryPlace{buffer, std::move(*range)};
        }

        const size_t vertexRoom = std::max(mesh.vertices.size(), std::clamp(vertexCount, k_minGeometryVertices, k_maxGeometryVertices));
        const size_t indexRoom = std::max(mesh.indices.size(), std::clamp(indexCount, k_minGeometryIndices, k_maxGeometryIndices));

        makeRoom(GeometryBuffer::getMemorySize(vertexRoom, indexRoom));

        const std::shared_ptr<GeometryBuffer> buffer = GeometryBuffer::create(m_device, vertexRoom, indexRoom);

        if(!buffer)
            return std::nullopt;

        std::optional<GeometryRange> range = buffer->allocate(mesh.vertices.size(), mesh.indices.size());

        if(!range)
        {
            VLX_ERROR("Mesh {} has no vertices or no triangles", mesh.name);
            return std::nullopt;
        }

        buffers.push_back(buffer);
        return GeometryPlace{buffer, std::move(*range)};
    }
} //namespace vlx::engine
