#include "engine/model_loader.hpp"

#include "engine/assets/texture_data.hpp"
#include "engine/primitives.hpp"
#include "engine/upload.hpp"

#include "assets/mesh_optimizer.hpp"
#include "assets/shared_corners.hpp"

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

        struct DecodingTexture
        {
            size_t index{0};
            std::future<std::optional<assets::TextureData>> data;
        };

        std::optional<assets::TextureData> decodeTexture(const std::filesystem::path& path)
        {
            assets::TextureData data;

            if(!assets::loadTexture(path, data))
                return std::nullopt;

            return data;
        }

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

        if(const auto found = m_models.find(key); found != m_models.end())
            return &found->second;

        Model model;

        if(!upload(key, model))
            return nullptr;

        return &m_models.emplace(key, std::move(model)).first->second;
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

        if(!uploadMeshes(std::span(&data, 1), materials, meshes))
            return {};

        meshes.front().primitive = primitive;
        return m_primitives.emplace(primitive, m_assets.add(std::move(meshes.front()))).first->second;
    }

    void ModelLoader::unloadAll()
    {
        m_device.waitIdle();

        m_models.clear();
        m_primitives.clear();
        m_geometry.reset();
        m_assets.clear();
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

    bool ModelLoader::upload(const std::filesystem::path& path, Model& out)
    {
        assets::ModelData model;

        if(!assets::loadModel(path, model))
            return false;

        makeNamesUnique(model.meshes);

        const assets::AssetId source = m_database.findId(path).value_or(assets::AssetId{});
        assets::AssetMeta meta;

        if(source.isValid())
            assets::loadAssetMeta(assets::getMetaPath(path), meta);
        else
            VLX_WARN("{} is not a project asset, scenes can not save its meshes", core::toUtf8(path));

        std::vector<std::future<PreparedMesh>> preparing = prepareMeshes(model, meta);

        const auto textureStart = std::chrono::steady_clock::now();

        const size_t textureCount = model.texturesData.size();
        std::vector<TextureId> textureIds(textureCount);
        std::vector<bool> hasAlpha(textureCount, false);
        std::vector<bool> used(textureCount, false);

        for(const assets::MaterialData& material : model.materialsData)
        {
            if(material.baseColorTexture < textureCount)
                used[material.baseColorTexture] = true;

            if(material.normalTexture < textureCount)
                used[material.normalTexture] = true;

            if(material.emissiveTexture < textureCount)
                used[material.emissiveTexture] = true;

            const uint32_t orm = findOrmTexture(material);

            if(orm < textureCount)
                used[orm] = true;
        }

        size_t loadedTextures = 0;
        uint64_t textureBytes = 0;

        std::deque<DecodingTexture> decoding;
        size_t nextTexture = 0;

        const auto fillQueue = [&]
        {
            for(; nextTexture < textureCount && decoding.size() < m_threadPool.getThreadCount(); ++nextTexture)
            {
                if(!used[nextTexture])
                    continue;

                auto data = m_threadPool.submit([path = model.texturesData[nextTexture].path] { return decodeTexture(path); });
                decoding.push_back({nextTexture, std::move(data)});
            }
        };

        fillQueue();

        while(!decoding.empty())
        {
            const size_t index = decoding.front().index;
            const std::optional<assets::TextureData> data = decoding.front().data.get();

            decoding.pop_front();
            fillQueue();

            if(!data)
                continue;

            const assets::TextureRef& ref = model.texturesData[index];
            auto texture = uploadTexture(m_device, *data, ref.srgb);

            if(!texture)
            {
                VLX_ERROR("Failed to upload texture {}", core::toUtf8(ref.path));
                continue;
            }

            textureIds[index] = m_assets.add(std::move(texture));
            hasAlpha[index] = data->format == gpu::Format::BC3Unorm;
            textureBytes += data->bytes.size();
            ++loadedTextures;
        }

        const double textureMs = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - textureStart).count();

        std::vector<MaterialId> materialIds;
        materialIds.reserve(model.materialsData.size());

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
                material.baseColor = textureIds[materialData.baseColorTexture];

                if(hasAlpha[materialData.baseColorTexture])
                    material.alphaMode = assets::AlphaMode::Mask;
            }

            if(materialData.normalTexture < textureCount)
                material.normal = textureIds[materialData.normalTexture];

            if(materialData.emissiveTexture < textureCount)
                material.emissive = textureIds[materialData.emissiveTexture];

            if(material.emissive.valid() || materialData.emissiveTexture == assets::MaterialData::k_noTexture)
                material.emissiveColor = materialData.emissive;

            const uint32_t orm = findOrmTexture(materialData);

            if(orm < textureCount)
            {
                material.orm = textureIds[orm];
                material.metallic = 1.0f;
                material.roughness = 1.0f;
                material.occlusionStrength = materialData.occlusionTexture == orm ? 1.0f : 0.0f;
            }
            else
            {
                material.metallic = materialData.metallicTexture != assets::MaterialData::k_noTexture ? 0.0f : materialData.metallic;
                material.roughness = materialData.roughnessTexture != assets::MaterialData::k_noTexture ? 0.5f : materialData.roughness;
            }

            materialIds.push_back(m_assets.add(std::move(material)));
        }

        const auto waitStart = std::chrono::steady_clock::now();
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

        if(!uploadMeshes(model.meshes, materialIds, meshes))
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

        VLX_INFO("Loaded {}: {} meshes, {} instances, {} tris, load {:.1f} ms, upload {:.1f} ms",
            core::toUtf8(path.filename()), model.meshes.size(), model.instances.size(), model.getTriangleCount(), model.loadMs, uploadMs);
        VLX_INFO("Detail levels: {:.1f} MB of indices, waited {:.1f} ms after the textures", levelIndices * sizeof(uint32_t) / (1024.0 * 1024.0), waitMs);
        VLX_INFO("Textures: {} loaded, {:.1f} MB, {:.1f} ms", loadedTextures, textureBytes / (1024.0 * 1024.0), textureMs);
        VLX_INFO("Asset store: {} meshes, {} materials, {} textures", m_assets.getMeshCount(), m_assets.getMaterialCount(), m_assets.getTextureCount());

        out.instances = std::move(model.instances);
        return true;
    }

    bool ModelLoader::uploadMeshes(std::span<const assets::MeshData> meshes, std::span<const MaterialId> materials, std::vector<Mesh>& out)
    {
        size_t vertexCount = 0;
        size_t indexCount = 0;

        for(const assets::MeshData& mesh : meshes)
        {
            vertexCount += mesh.vertices.size();
            indexCount += mesh.indices.size();
        }

        out.reserve(meshes.size());

        for(const assets::MeshData& mesh : meshes)
        {
            if(!m_geometry || !m_geometry->fits(mesh.vertices.size(), mesh.indices.size()))
            {
                const size_t vertexRoom = std::max(mesh.vertices.size(), std::clamp(vertexCount, k_minGeometryVertices, k_maxGeometryVertices));
                const size_t indexRoom = std::max(mesh.indices.size(), std::clamp(indexCount, k_minGeometryIndices, k_maxGeometryIndices));

                m_geometry = GeometryBuffer::create(m_device, vertexRoom, indexRoom);
            }

            if(!m_geometry || !uploadMesh(m_geometry, mesh, materials, out.emplace_back()))
                return false;

            vertexCount -= mesh.vertices.size();
            indexCount -= mesh.indices.size();
        }

        return true;
    }
} //namespace vlx::engine
