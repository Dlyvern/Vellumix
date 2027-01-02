#include "far/far_materials.hpp"

#include "model_reader.hpp"
#include "model_settings.hpp"
#include "model_textures.hpp"
#include "streamed_textures.hpp"

#include "engine/assets/material_file.hpp"
#include "engine/model_loader.hpp"
#include "engine/primitives.hpp"

#include "vellumix/core/log.hpp"
#include "vellumix/core/path.hpp"

#include <algorithm>
#include <chrono>
#include <string>
#include <utility>

namespace vlx::engine
{
    struct FarMaterials::Source
    {
        assets::AssetId id;
        State state{State::Waiting};
        std::unique_ptr<ModelReader> reader;
        Model model;
        std::unique_ptr<ModelTextures> textures;
        bool isOutdated{false};

        bool isFinished() const
        {
            return state == State::Ready || state == State::Failed;
        }

        MaterialId find(const std::string& name) const
        {
            if(state != State::Ready)
                return {};

            const std::vector<ModelTextures::UsedMaterial>& materials = textures->getMaterials();
            const auto found = std::ranges::find(materials, name, [](const ModelTextures::UsedMaterial& material) { return material.data.name; });
            return found != materials.end() ? model.materials[static_cast<size_t>(found - materials.begin())] : MaterialId{};
        }
    };

    FarMaterials::FarMaterials(gpu::Device& device, AssetStore& assets, const assets::AssetDatabase& database, core::ThreadPool& threadPool, StreamedTextures& streamedTextures)
        : m_device(device), m_assets(assets), m_database(database), m_threadPool(threadPool), m_streamedTextures(streamedTextures)
    {

    }

    FarMaterials::~FarMaterials() = default;

    void FarMaterials::setPack(std::shared_ptr<const PackFile> pack)
    {
        m_pack = std::move(pack);
    }

    std::optional<std::vector<MaterialId>> FarMaterials::find(const std::vector<FarMaterial>& materials)
    {
        std::vector<MaterialId> found;
        found.reserve(materials.size());
        bool isComplete = true;

        for(const FarMaterial& material : materials)
        {
            const std::optional<MaterialId> id = find(material);
            isComplete = isComplete && id;
            found.push_back(id.value_or(MaterialId{}));
        }

        return isComplete ? std::optional(std::move(found)) : std::nullopt;
    }

    std::optional<MaterialId> FarMaterials::find(const FarMaterial& material)
    {
        if(material.file.isValid())
        {
            const Source* own = request(material.file);

            if(own && !own->isFinished())
                return std::nullopt;

            if(own && own->state == State::Ready && !own->model.materials.empty())
                return own->model.materials.front();
        }

        if(!material.model.isValid())
            return getPrimitiveMaterial();

        const Source* model = request(material.model);

        if(model && !model->isFinished())
            return std::nullopt;

        return model ? model->find(material.name) : MaterialId{};
    }

    void FarMaterials::update(LoadBudget& budget, bool loadsTextures)
    {
        std::erase_if(m_cancelledReaders, [](const std::unique_ptr<ModelReader>& reader) { return reader->waitFor(std::chrono::milliseconds(0)); });
        startReading();

        for(const auto& [path, source] : m_sources)
        {
            if(budget.isSpent())
                return;

            if(source->state == State::Reading && source->reader->waitFor(std::chrono::milliseconds(0)))
                finishReading(path, *source);

            if(source->state == State::Uploading && source->textures->addSmallVersions(source->model, budget))
                source->state = State::Ready;

            if(source->state != State::Ready)
                continue;

            if(source->isOutdated)
                applySettings(path, *source);

            if(loadsTextures && !source->textures->isComplete())
                loadNextTexture(*source, budget);
        }
    }

    void FarMaterials::clear()
    {
        for(const auto& [path, source] : m_sources)
        {
            if(source->reader)
            {
                source->reader->cancel();
                m_cancelledReaders.push_back(std::move(source->reader));
            }

            for(const MaterialId material : source->model.materials)
                m_assets.remove(material);

            for(const TextureId texture : source->model.textures)
                m_assets.remove(texture);
        }

        if(m_primitiveMaterial.valid())
            m_assets.remove(m_primitiveMaterial);

        m_sources.clear();
        m_primitiveMaterial = {};
    }

    void FarMaterials::reloadModel(const std::filesystem::path& model)
    {
        if(const auto source = m_sources.find(model.lexically_normal()); source != m_sources.end())
            source->second->isOutdated = true;
    }

    void FarMaterials::reloadMaterial(const std::filesystem::path& material)
    {
        const std::filesystem::path path = material.lexically_normal();

        for(const auto& [model, source] : m_sources)
        {
            const assets::ImportSettings settings = readModelSettings(m_database, model);
            source->isOutdated |= std::ranges::any_of(settings.materials, [&](const auto& used) { return used.second.file && m_database.findPath(*used.second.file) == path; });
        }
    }

    void FarMaterials::reloadTexture(const std::filesystem::path& texture)
    {
        const std::optional<std::filesystem::path> path = m_database.findTexture(texture);

        if(!path)
            return;

        for(const auto& [model, source] : m_sources)
            source->isOutdated |= source->textures && source->textures->uses(*path);
    }

    void FarMaterials::setMaximumSize(uint32_t size)
    {
        m_maximumSize = size;

        for(const auto& [path, source] : m_sources)
        {
            if(source->textures)
                source->textures->setMaximumSize(size);
        }
    }

    const FarMaterials::Source* FarMaterials::request(assets::AssetId id)
    {
        const std::optional<std::filesystem::path> path = m_database.findPath(id);

        if(!path)
            return nullptr;

        std::unique_ptr<Source>& source = m_sources[path->lexically_normal()];

        if(!source)
        {
            source = std::make_unique<Source>();
            source->id = id;
        }

        return source.get();
    }

    MaterialId FarMaterials::getPrimitiveMaterial()
    {
        if(!m_primitiveMaterial.valid())
            m_primitiveMaterial = m_assets.add(Primitives::makeMaterial());

        return m_primitiveMaterial;
    }

    void FarMaterials::startReading()
    {
        constexpr std::ptrdiff_t k_maxReaders = 4;
        std::ptrdiff_t count = std::ranges::count_if(m_sources, [](const auto& entry) { return entry.second->state == State::Reading; });

        for(const auto& [path, source] : m_sources)
        {
            if(count >= k_maxReaders)
                return;

            if(source->state != State::Waiting)
                continue;

            ModelReader::Source reading{path, source->id, m_database.getCacheDirectory(), {}, m_pack, true};

            if(!m_pack)
                reading.materials = findModelMaterials(m_database, path, readModelSettings(m_database, path));

            source->reader = std::make_unique<ModelReader>(m_threadPool, std::move(reading));
            source->state = State::Reading;
            ++count;
        }
    }

    void FarMaterials::finishReading(const std::filesystem::path& path, Source& source)
    {
        std::optional<ModelReader::Result> result = source.reader->take();
        source.reader.reset();

        if(!result)
        {
            VLX_WARN("The materials of {} could not be read, its far versions are gray", core::toUtf8(path.filename()));
            source.state = State::Failed;
            return;
        }

        constexpr auto k_purpose = MaterialTextures::Purpose::FarMeshes;
        std::optional<ModelReader::Packed>& packed = result->packed;
        MaterialTextures materials = packed ? MaterialTextures(m_database, std::move(packed->materials), k_purpose) : MaterialTextures(m_database, result->model, readModelSettings(m_database, path), result->materials, k_purpose);

        source.textures = std::make_unique<ModelTextures>(m_device, m_assets, m_threadPool, m_database, std::move(materials), &m_streamedTextures);
        source.textures->setMaximumSize(m_maximumSize);
        source.state = State::Uploading;
    }

    void FarMaterials::loadNextTexture(Source& source, LoadBudget& budget)
    {
        if(!source.textures->hasTaken())
            source.textures->takeNext(false);

        source.textures->uploadTaken(budget);
        source.textures->showArrived(source.model);
    }

    void FarMaterials::applySettings(const std::filesystem::path& path, Source& source)
    {
        const assets::ImportSettings settings = readModelSettings(m_database, path);

        source.isOutdated = false;
        source.textures->setMaterials(settings, assets::loadMaterials(findModelMaterials(m_database, path, settings)));
        source.textures->applyTo(source.model);
    }
} //namespace vlx::engine
