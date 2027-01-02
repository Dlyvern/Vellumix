#include "model_reader.hpp"

#include "assets/mesh_optimizer.hpp"
#include "assets/mesh_packer.hpp"
#include "assets/shared_corners.hpp"
#include "assets/texture_density.hpp"
#include "pack/pack_file.hpp"
#include "pack/pack_model.hpp"
#include "pack/pack_names.hpp"
#include "pack/pack_texture.hpp"

#include "vellumix/core/log.hpp"
#include "vellumix/core/path.hpp"

#include <format>
#include <string>
#include <unordered_set>
#include <utility>

namespace vlx::engine
{
    ModelReader::ModelReader(core::ThreadPool& threadPool, Source source) : m_threadPool(threadPool), m_source(std::move(source))
    {
        m_result = std::async(std::launch::async, [this] { return read(); });
    }

    ModelReader::~ModelReader()
    {
        cancel();
    }

    void ModelReader::cancel()
    {
        m_cancelled = true;
    }

    bool ModelReader::waitFor(std::chrono::milliseconds time) const
    {
        return m_result.wait_for(time) == std::future_status::ready;
    }

    std::optional<ModelReader::Result> ModelReader::take()
    {
        return m_result.get();
    }

    ModelReader::Step ModelReader::getStep() const
    {
        return m_step;
    }

    float ModelReader::getFraction() const
    {
        return m_fraction;
    }

    template<typename T>
    void ModelReader::makeNamesUnique(std::vector<T>& items)
    {
        std::unordered_set<std::string> names;

        for(T& item : items)
        {
            const std::string original = item.name;

            for(int number = 2; !names.insert(item.name).second; ++number)
                item.name = std::format("{}#{}", original, number);
        }
    }

    std::optional<ModelReader::Result> ModelReader::read()
    {
        constexpr float k_importShare = 0.6f;

        if(m_source.pack)
            return readPacked();

        const assets::ModelCache cache(m_source.cacheDirectory);

        Result result;
        result.materials = assets::loadMaterials(m_source.materials);

        if(m_source.path.extension() == assets::k_materialExtension)
        {
            if(result.materials.empty())
                return std::nullopt;

            result.model.materialsData.emplace_back().name = result.materials.begin()->first;
            return result;
        }

        result.cacheKey = assets::ModelCache::makeKey(m_source.id, m_source.path);

        if(m_source.onlyMaterials && result.cacheKey && cache.loadMaterials(*result.cacheKey, m_source.path, result.model))
            return result;

        result.cached = result.cacheKey && cache.load(*result.cacheKey, m_source.path, result.model, [this](float fraction) { m_fraction = fraction; });

        if(result.cached)
            return result;

        const auto report = [this](float fraction)
        {
            m_fraction = fraction * k_importShare;
            return !m_cancelled;
        };

        m_step = Step::Importing;

        if(!assets::loadModel(m_source.path, result.model, report) || m_cancelled)
            return std::nullopt;

        m_step = Step::MakingLevels;
        m_fraction = k_importShare;

        const auto start = std::chrono::steady_clock::now();

        makeNamesUnique(result.model.meshes);
        makeNamesUnique(result.model.materialsData);

        if(m_source.onlyMaterials)
            return result;

        result.model.packedMeshes = collectMeshes(prepareMeshes(result.model));
        result.levelMs = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();

        if(m_cancelled)
            return std::nullopt;

        return result;
    }

    std::optional<ModelReader::Result> ModelReader::readPacked() const
    {
        const auto start = std::chrono::steady_clock::now();
        const std::string materials = pack::getMaterialsName(m_source.id);
        const bool readsMaterials = m_source.onlyMaterials && m_source.pack->find(materials);
        std::optional<PackModel> model = PackModel::read(m_source.pack->read(readsMaterials ? materials : pack::getModelName(m_source.id)));

        if(!model || m_cancelled)
            return std::nullopt;

        Result result;
        Packed& packed = result.packed.emplace();
        result.model.packedMeshes.reserve(model->meshes.size());

        for(PackModel::Mesh& mesh : model->meshes)
        {
            packed.settings.meshes.insert_or_assign(mesh.mesh.name, mesh.settings);
            result.model.packedMeshes.push_back(std::move(mesh.mesh));
        }

        result.model.instances = std::move(model->instances);
        packed.materials.materials = std::move(model->materials);
        packed.materials.textures.reserve(model->textures.size());

        for(const auto& [number, srgb, kind, tiling, alwaysFullSize, combined] : model->textures)
        {
            std::optional<assets::TextureFile> file = number != PackModel::Texture::k_none ? findPackTexture(*m_source.pack, pack::getTextureName(number)) : std::nullopt;
            packed.materials.textures.push_back({std::move(file), srgb, kind, tiling, alwaysFullSize, combined});
        }

        result.model.loadMs = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
        return result;
    }

    std::vector<std::vector<uint32_t>> ModelReader::findSharedCorners(const assets::ModelData& model)
    {
        std::vector<std::future<std::vector<assets::OpenCorner>>> searching;
        searching.reserve(model.meshes.size());

        for(const assets::MeshData& mesh : model.meshes)
        {
            searching.push_back(m_threadPool.submit([this, &mesh]
            {
                return m_cancelled ? std::vector<assets::OpenCorner>() : assets::findOpenCorners(mesh);
            }));
        }

        std::vector<std::vector<assets::OpenCorner>> openCorners;
        openCorners.reserve(searching.size());

        for(std::future<std::vector<assets::OpenCorner>>& search : searching)
            openCorners.push_back(search.get());

        return assets::findSharedCorners(model, openCorners);
    }

    std::vector<std::future<ModelReader::PreparedMesh>> ModelReader::prepareMeshes(assets::ModelData& model)
    {
        std::vector<std::vector<uint32_t>> sharedCorners = findSharedCorners(model);

        std::vector<std::future<PreparedMesh>> preparing;
        preparing.reserve(model.meshes.size());

        for(size_t i = 0; i < model.meshes.size(); ++i)
        {
            preparing.push_back(m_threadPool.submit([this, mesh = std::move(model.meshes[i]), corners = std::move(sharedCorners[i])]() mutable
            {
                PreparedMesh prepared;

                if(m_cancelled)
                    return prepared;

                assets::MeshPacker packer(mesh);
                packer.snapPositions();

                assets::MeshOptimizer optimizer(mesh);
                optimizer.addLevels(corners);
                prepared.keptSurface = optimizer.getKeptSurface();

                assets::TextureDensity::measure(mesh);
                optimizer.reorder();
                prepared.mesh = packer.pack();
                return prepared;
            }));
        }

        model.meshes.clear();
        return preparing;
    }

    std::vector<assets::PackedMesh> ModelReader::collectMeshes(std::vector<std::future<PreparedMesh>> preparing)
    {
        constexpr float k_minKeptSurface = 0.6f;
        constexpr size_t k_maxNames = 5;

        assets::AssetMeta meta;

        if(m_source.id.isValid())
            assets::loadAssetMeta(assets::getMetaPath(m_source.path), meta);

        std::vector<assets::PackedMesh> meshes;
        meshes.reserve(preparing.size());

        const float firstFraction = m_fraction;
        std::string names;
        size_t thinned = 0;

        for(std::future<PreparedMesh>& future : preparing)
        {
            PreparedMesh prepared = future.get();
            const bool usesLevels = meta.importSettings.getMesh(prepared.mesh.name).detail != DetailLevel::Full;

            if(usesLevels && prepared.keptSurface < k_minKeptSurface && ++thinned <= k_maxNames)
                names += std::format("{}{} ({:.0f}%)", names.empty() ? "" : ", ", prepared.mesh.name, prepared.keptSurface * 100.0f);

            meshes.push_back(std::move(prepared.mesh));
            m_fraction = firstFraction + (1.0f - firstFraction) * static_cast<float>(meshes.size()) / static_cast<float>(preparing.size());
        }

        if(thinned > 0 && !m_cancelled)
            VLX_WARN("Meshes of {} that keep little of their surface when they are far away ({}): {}{}. Set their detail to Full in the import settings to always draw them in full",
                core::toUtf8(m_source.path.filename()), thinned, names, thinned > k_maxNames ? ", ..." : "");

        return meshes;
    }
} //namespace vlx::engine
