#include "model_textures.hpp"

#include "engine/model_loader.hpp"
#include "engine/upload.hpp"

#include "assets/dds_loader.hpp"
#include "streamed_textures.hpp"

#include "vellumix/core/log.hpp"
#include "vellumix/core/path.hpp"

#include <algorithm>
#include <utility>

namespace vlx::engine
{
    namespace
    {
        constexpr uint32_t k_smallSide = 128;
        constexpr std::chrono::milliseconds k_showInterval{250};
    } //namespace

    ModelTextures::ModelTextures(gpu::Device& device, AssetStore& assets, core::ThreadPool& threadPool, const assets::AssetDatabase& database, MaterialTextures materialTextures, StreamedTextures* streamedTextures)
        : m_device(device), m_assets(assets), m_threadPool(threadPool), m_database(database), m_cache(database.getCacheDirectory(), database.getRoot()), m_streamedTextures(streamedTextures), m_materialTextures(std::move(materialTextures)), m_start(Clock::now())
    {
        resizeLists();

        m_imports = m_materialTextures.findImports();
        m_tilings = findTilings();
        m_smallVersions.resize(m_imports.size());

        for(size_t index = 0; index < m_imports.size(); ++index)
        {
            m_finished[index] = !m_imports[index].has_value();

            if(m_imports[index])
            {
                m_waiting.push_back(index);
                m_smallVersions[index] = m_threadPool.submit([&device = m_device, cache = m_cache, texture = m_materialTextures.getSource(index), settings = *m_imports[index], srgb = getSources()[index].srgb, canStream = m_streamedTextures != nullptr]
                {
                    SmallVersion small = readSmallVersion(cache, texture, settings);

                    if(canStream)
                        small.file = findFile(cache, texture, settings);

                    if(!small.data.mipmaps.empty())
                        small.memory = gpu::TextureMemory::create(device, describeTexture(small.data, srgb));

                    return small;
                });
            }
        }
    }

    bool ModelTextures::addSmallVersions(Model& model, LoadBudget& budget)
    {
        model.textures.resize(m_materialTextures.getTextureCount());

        for(; m_nextSmallVersion < m_smallVersions.size(); ++m_nextSmallVersion)
        {
            const size_t index = m_nextSmallVersion;
            std::future<SmallVersion>& reading = m_smallVersions[index];

            if(!reading.valid())
                continue;

            if(budget.isSpent() || (!budget.isUnlimited() && reading.wait_for(std::chrono::seconds(0)) != std::future_status::ready))
                return false;

            SmallVersion small = reading.get();
            m_hasAlpha[index] = small.data.format == gpu::Format::BC3Unorm;
            m_sourceBytes[index] = small.sourceBytes;
            m_totalBytes += small.sourceBytes;
            budget.spend(small.data.bytes.size());

            if(small.data.mipmaps.empty())
                continue;

            auto texture = uploadTexture(m_device, small.data, getSources()[index].srgb, std::move(small.memory));

            if(!texture)
                continue;

            model.textures[index] = m_assets.add(std::move(texture), assets::makeLookChecksum(small.data), m_tilings[index]);

            if(!small.file || !startsSmall(index))
                continue;

            m_longerSides[index] = std::max(small.data.width, small.data.height);
            m_readBytes += small.sourceBytes;
            m_finished[index] = true;
            stream(index, model.textures[index], std::move(*small.file));
        }

        m_smallVersions.clear();
        std::erase_if(m_waiting, [this](size_t index) { return m_streamed[index]; });
        model.materials.reserve(getMaterials().size());

        for(const UsedMaterial& material : getMaterials())
            model.materials.push_back(m_assets.add(makeMaterial(material, model)));

        m_lastShown = Clock::now();
        return true;
    }

    void ModelTextures::setMaterials(const assets::ImportSettings& settings, const assets::MaterialFiles& files)
    {
        m_materialTextures.setMaterials(settings, files);
        resizeLists();
    }

    void ModelTextures::resizeLists()
    {
        const size_t count = m_materialTextures.getTextureCount();
        m_imports.resize(count);
        m_sourceBytes.resize(count);
        m_finished.resize(count, true);
        m_streamed.resize(count);
        m_hasAlpha.resize(count);
        m_longerSides.resize(count);
    }

    bool ModelTextures::usesTexture(const UsedMaterial& material, const std::vector<bool>& textures)
    {
        const auto isPart = [&textures](uint32_t texture) { return texture < textures.size() && textures[texture]; };
        const assets::MaterialData& data = material.data;

        if(isPart(data.baseColorTexture) || isPart(data.normalTexture) || isPart(data.emissiveTexture) || isPart(material.orm))
            return true;

        return std::ranges::any_of(material.boxValues, [&](const BoxValue& box) { return box.texture && isPart(*box.texture); });
    }

    void ModelTextures::applyTo(Model& model)
    {
        restartCounting();
        model.textures.resize(m_materialTextures.getTextureCount());

        const std::vector<std::optional<assets::TextureImport>> previous = std::exchange(m_imports, m_materialTextures.findImports());

        for(size_t index = 0; index < m_imports.size(); ++index)
        {
            if(m_imports[index] == previous[index])
                continue;

            std::erase(m_waiting, index);
            m_finished[index] = !m_imports[index].has_value();
            m_streamed[index] = false;

            if(!m_imports[index])
            {
                m_assets.remove(model.textures[index]);
                model.textures[index] = {};
                continue;
            }

            m_sourceBytes[index] = m_materialTextures.getSource(index).getFileBytes();
            m_totalBytes += m_sourceBytes[index];
            m_waiting.push_back(index);
        }

        m_tilings = findTilings();

        for(size_t index = 0; index < m_tilings.size(); ++index)
            m_assets.setTiling(model.textures[index], m_tilings[index]);

        for(size_t index = 0; index < m_streamed.size(); ++index)
        {
            if(m_streamed[index])
                m_streamedTextures->setAlwaysFullSize(model.textures[index], m_materialTextures.isAlwaysFullSize(index));
        }

        const std::vector<UsedMaterial>& materials = getMaterials();

        for(size_t index = 0; index < materials.size(); ++index)
            m_assets.replace(model.materials[index], makeMaterial(materials[index], model));
    }

    void ModelTextures::setMaximumSize(uint32_t size)
    {
        if(size == m_maximumSize)
            return;

        restartCounting();

        std::vector<bool> isWaiting(m_imports.size());

        for(const size_t index : m_waiting)
            isWaiting[index] = true;

        for(size_t index = 0; index < m_imports.size(); ++index)
        {
            if(!m_imports[index] || m_streamed[index] || isWaiting[index] || !changesWith(index, size))
                continue;

            m_finished[index] = false;
            m_totalBytes += m_sourceBytes[index];
            m_waiting.push_back(index);
        }

        m_maximumSize = size;
    }

    bool ModelTextures::changesWith(size_t index, uint32_t maximumSize) const
    {
        const uint32_t own = m_imports[index]->maximumSize;
        const uint32_t before = std::min(own, m_maximumSize);
        const uint32_t after = std::min(own, maximumSize);

        if(!m_finished[index])
            return before != after;

        const uint32_t nextLargerSide = m_longerSides[index] * 2 + 1;
        return after < before ? m_longerSides[index] > after : after > before && nextLargerSide > before;
    }

    void ModelTextures::restartCounting()
    {
        if(!isComplete())
            return;

        m_start = Clock::now();
        m_loadedCount = 0;
        m_cachedCount = 0;
        m_loadedBytes = 0;
        m_totalBytes = 0;
        m_readBytes = 0;
    }

    bool ModelTextures::alwaysStreams() const
    {
        return m_materialTextures.getPurpose() == MaterialTextures::Purpose::FarMeshes;
    }

    bool ModelTextures::isStreaming() const
    {
        return m_streamedTextures && (m_streamedTextures->isEnabled() || alwaysStreams());
    }

    bool ModelTextures::startsSmall(size_t index) const
    {
        return isStreaming() && m_longerSides[index] == 0;
    }

    void ModelTextures::stream(size_t index, TextureId texture, assets::TextureFile file)
    {
        const bool isCutout = m_imports[index]->kind == assets::TextureKind::Cutout || m_hasAlpha[index];

        m_streamed[index] = true;
        m_streamedTextures->add({texture, std::move(file), m_longerSides[index], m_imports[index]->maximumSize, getSources()[index].srgb, isCutout, m_materialTextures.isAlwaysFullSize(index), alwaysStreams()});
    }

    void ModelTextures::startReading()
    {
        if(isStreaming() && !m_smallVersions.empty())
            return;

        while(!m_waiting.empty() && m_reading.size() < m_threadPool.getThreadCount())
        {
            const size_t index = m_waiting.front();
            m_waiting.pop_front();

            const bool saves = m_materialTextures.getPurpose() != MaterialTextures::Purpose::Preview || !m_materialTextures.isCombined(index);

            assets::TextureImport settings = *m_imports[index];
            settings.maximumSize = std::min(settings.maximumSize, m_maximumSize);

            assets::TextureImport firstSettings = settings;

            if(startsSmall(index))
                firstSettings.maximumSize = std::min(settings.maximumSize, k_smallSide);

            auto texture = m_threadPool.submit([&device = m_device, cache = m_cache, source = m_materialTextures.getSource(index), settings, firstSettings, srgb = getSources()[index].srgb, saves, canStream = m_streamedTextures != nullptr]
            {
                ReadTexture read;
                read.imported = assets::ImportedTexture::load(cache, source, firstSettings, saves);

                if(canStream)
                    read.file = findFile(cache, source, settings);

                if(!read.file && firstSettings != settings)
                    read.imported = assets::ImportedTexture::load(cache, source, settings, saves);

                if(read.imported)
                    read.memory = gpu::TextureMemory::create(device, describeTexture(read.imported->data, srgb));

                return read;
            });

            m_reading.push_back({index, std::move(texture)});
        }
    }

    std::optional<uint64_t> ModelTextures::takeNext(bool wait)
    {
        startReading();

        if(m_reading.empty())
            return std::nullopt;

        ReadingTexture& next = m_reading.front();

        if(!wait && next.texture.wait_for(std::chrono::seconds(0)) != std::future_status::ready)
            return std::nullopt;

        m_taken = TakenTexture{next.index, next.texture.get(), nullptr};
        m_readBytes += m_sourceBytes[next.index];

        m_reading.pop_front();
        startReading();

        const std::optional<assets::ImportedTexture>& imported = m_taken->read.imported;
        return imported ? imported->data.bytes.size() : 0;
    }

    bool ModelTextures::hasTaken() const
    {
        return m_taken.has_value();
    }

    void ModelTextures::uploadTaken(LoadBudget& budget)
    {
        if(!m_taken)
            return;

        std::optional<assets::ImportedTexture>& imported = m_taken->read.imported;

        if(imported && !uploadParts(*m_taken, imported->data, budget))
            return;

        ArrivedTexture& arrived = m_arrived.emplace_back();
        arrived.index = m_taken->index;
        arrived.texture = std::move(m_taken->texture);
        arrived.file = std::move(m_taken->read.file);

        if(imported)
            arrived.look = assets::makeLookChecksum(imported->data);

        if(arrived.texture)
        {
            m_hasAlpha[arrived.index] = imported->data.format == gpu::Format::BC3Unorm;
            m_longerSides[arrived.index] = std::max(imported->data.width, imported->data.height);
            m_loadedBytes += imported->data.bytes.size();
            m_cachedCount += imported->cached;
            ++m_loadedCount;
        }
        else if(imported)
        {
            VLX_ERROR("Failed to upload texture {}", core::toUtf8(m_materialTextures.getSource(arrived.index).getFiles().front()));
        }

        m_threadPool.submit([unneeded = std::move(imported)] {});
        m_taken.reset();
    }

    bool ModelTextures::uploadParts(TakenTexture& taken, const assets::TextureData& data, LoadBudget& budget)
    {
        if(!taken.texture)
        {
            gpu::TextureDesc desc = describeTexture(data, getSources()[taken.index].srgb);
            desc.data = nullptr;
            taken.texture = gpu::Texture::create(m_device, desc, std::move(taken.read.memory));
        }

        while(taken.texture && taken.texture->getMissingBytes() > 0)
        {
            if(budget.isSpent())
                return false;

            const uint64_t part = std::min(budget.getNextPart(), taken.texture->getMissingBytes());
            budget.spend(part);

            if(!taken.texture->uploadNextPart(data.bytes.data(), part))
                taken.texture.reset();
        }

        return true;
    }

    void ModelTextures::showArrived(Model& model)
    {
        if(m_arrived.empty() || (!isAllRead() && Clock::now() - m_lastShown < k_showInterval))
            return;

        std::vector<bool> changed(m_materialTextures.getTextureCount());

        for(ArrivedTexture& arrived : m_arrived)
        {
            m_finished[arrived.index] = true;
            changed[arrived.index] = true;

            if(arrived.texture && m_imports[arrived.index])
            {
                m_assets.remove(model.textures[arrived.index]);
                model.textures[arrived.index] = m_assets.add(std::move(arrived.texture), arrived.look, m_tilings[arrived.index]);

                if(arrived.file)
                    stream(arrived.index, model.textures[arrived.index], std::move(*arrived.file));
            }
        }

        m_arrived.clear();

        const std::vector<UsedMaterial>& materials = getMaterials();

        for(size_t index = 0; index < materials.size(); ++index)
        {
            if(usesTexture(materials[index], changed))
                m_assets.replace(model.materials[index], makeMaterial(materials[index], model));
        }

        m_lastShown = Clock::now();
    }

    bool ModelTextures::isComplete() const
    {
        return isAllRead() && m_arrived.empty();
    }

    bool ModelTextures::hasMissing(const Model& model) const
    {
        for(uint32_t index = 0; index < m_materialTextures.getTextureCount(); ++index)
        {
            if(isMissing(index, model))
                return true;
        }

        return false;
    }

    uint64_t ModelTextures::getTotalBytes() const
    {
        return m_totalBytes;
    }

    uint64_t ModelTextures::getReadBytes() const
    {
        return std::min(m_readBytes, m_totalBytes);
    }

    void ModelTextures::logResult(const std::filesystem::path& path) const
    {
        const double milliseconds = std::chrono::duration<double, std::milli>(Clock::now() - m_start).count();

        VLX_INFO("Textures of {}: {} loaded ({} from the import cache), {:.1f} MB, complete after {:.1f} ms",
            core::toUtf8(path.filename()), m_loadedCount, m_cachedCount, m_loadedBytes / (1024.0 * 1024.0), milliseconds);
    }

    bool ModelTextures::uses(const std::filesystem::path& texture) const
    {
        return findImport(texture).has_value();
    }

    std::optional<assets::TextureImport> ModelTextures::findImport(const std::filesystem::path& texture) const
    {
        const std::optional<size_t> index = findIndex(texture);
        return index ? m_imports[*index] : std::nullopt;
    }

    TextureId ModelTextures::findTexture(const std::filesystem::path& texture, const Model& model) const
    {
        const std::optional<size_t> index = findIndex(texture);
        return index && *index < model.textures.size() ? model.textures[*index] : TextureId{};
    }

    std::optional<size_t> ModelTextures::findIndex(const std::filesystem::path& texture) const
    {
        for(size_t index = 0; index < m_imports.size(); ++index)
        {
            if(m_imports[index] && std::ranges::any_of(m_materialTextures.getSource(index).getFiles(), [&](const std::filesystem::path& file) { return m_database.findTexture(file) == texture; }))
                return index;
        }

        return std::nullopt;
    }

    const std::vector<ModelTextures::UsedMaterial>& ModelTextures::getMaterials() const
    {
        return m_materialTextures.getMaterials();
    }

    const std::vector<assets::TextureRef>& ModelTextures::getSources() const
    {
        return m_materialTextures.getTextures();
    }

    assets::AlphaMode ModelTextures::guessAlphaMode(const assets::MaterialData& material) const
    {
        const assets::AlphaMode surface = material.getSurface();
        const bool hasAlpha = material.baseColorTexture < m_hasAlpha.size() && m_hasAlpha[material.baseColorTexture];
        return hasAlpha && surface == assets::AlphaMode::Opaque ? assets::AlphaMode::Mask : surface;
    }

    std::vector<gpu::TextureTiling> ModelTextures::findTilings() const
    {
        std::vector<gpu::TextureTiling> tilings(m_materialTextures.getTextureCount());

        for(size_t index = 0; index < tilings.size(); ++index)
        {
            if(m_imports[index])
                tilings[index] = m_materialTextures.findTiling(index);
        }

        return tilings;
    }

    ModelTextures::SmallVersion ModelTextures::readSmallVersion(const assets::TextureCache& cache, const assets::TextureSource& source, const assets::TextureImport& settings)
    {
        SmallVersion small;
        small.sourceBytes = source.getFileBytes();

        const uint32_t side = std::min(k_smallSide, settings.maximumSize);

        if(source.ready)
        {
            small.data = source.ready->load(source.ready->findLevel(side)).value_or(assets::TextureData{});
            return small;
        }

        const std::optional<assets::TextureCacheKey> key = cache.makeKey(source, settings);
        const bool isCached = key && cache.loadSmall(*key, side, small.data);

        if(!isCached && !source.channels)
            assets::loadSmallTexture(source.path, side, small.data);

        return small;
    }

    std::optional<assets::TextureFile> ModelTextures::findFile(const assets::TextureCache& cache, const assets::TextureSource& source, const assets::TextureImport& settings)
    {
        if(source.ready)
            return source.ready;

        const std::optional<assets::TextureCacheKey> key = cache.makeKey(source, settings);

        if(std::optional<assets::TextureFile> file = key ? cache.find(*key) : std::nullopt)
            return file;

        return source.channels ? std::nullopt : assets::findDds(source.path);
    }

    bool ModelTextures::isAllRead() const
    {
        return m_waiting.empty() && m_reading.empty() && !m_taken;
    }

    bool ModelTextures::isMissing(uint32_t texture, const Model& model) const
    {
        return texture < m_materialTextures.getTextureCount() && !m_finished[texture] && !model.textures[texture].valid();
    }

    Material ModelTextures::makeMaterial(const UsedMaterial& used, const Model& model) const
    {
        const size_t textureCount = m_materialTextures.getTextureCount();
        const assets::MaterialData& data = used.data;
        const assets::MaterialSettings& settings = used.settings;

        Material material;
        material.name = data.name;
        material.source = used.source;
        material.isForFarMeshes = m_materialTextures.getPurpose() == MaterialTextures::Purpose::FarMeshes;
        material.baseColorFactor = data.baseColor;
        material.alphaMode = settings.alphaMode.value_or(guessAlphaMode(data));
        material.alphaCutoff = data.alphaCutoff;
        material.doubleSided = settings.doubleSided.value_or(material.alphaMode != assets::AlphaMode::Opaque);
        material.opacity = used.opacity;
        material.tint = used.tint;
        material.refraction = used.refraction;
        material.thickness = used.thickness;
        material.decalChanges = used.decalChanges;
        material.subsurface = settings.subsurface;
        material.subsurfaceColor = settings.subsurfaceColor;
        material.flutter = settings.flutter;
        material.repeat = used.repeat;

        if(data.baseColorTexture < textureCount)
        {
            material.baseColor = model.textures[data.baseColorTexture];

            if(isMissing(data.baseColorTexture, model))
            {
                const float alpha = material.alphaMode == assets::AlphaMode::Mask ? 0.0f : data.baseColor.a;
                material.baseColorFactor = math::Vec4(math::Vec3(data.baseColor) * MaterialTextures::k_missingColor, alpha);
            }
        }

        if(data.normalTexture < textureCount)
            material.normal = model.textures[data.normalTexture];

        if(data.emissiveTexture < textureCount)
            material.emissive = model.textures[data.emissiveTexture];

        if(material.emissive.valid() || data.emissiveTexture == assets::MaterialData::k_noTexture)
            material.emissiveColor = data.emissive;

        if(used.orm < textureCount && model.textures[used.orm].valid())
        {
            const bool isSpecular = data.hasPackedSpecular() && !m_materialTextures.isCombined(used.orm);
            const bool hasOcclusion = !isSpecular && data.occlusionTexture != assets::MaterialData::k_noTexture;

            material.orm = model.textures[used.orm];
            material.metallic = isSpecular ? 1.0f : data.metallic;
            material.roughness = isSpecular ? 1.0f : data.roughness;
            material.occlusionStrength = hasOcclusion ? used.occlusion : 0.0f;
        }
        else
        {
            material.metallic = data.metallicTexture != assets::MaterialData::k_noTexture ? 0.0f : data.metallic;
            material.roughness = data.roughnessTexture != assets::MaterialData::k_noTexture ? 0.5f : data.roughness;
        }

        material.shader = used.shader;

        for(const BoxValue& box : used.boxValues)
        {
            ShaderValue& value = material.shaderValues.emplace_back();
            value.value = box.value;
            value.smallestRepeat = box.smallestRepeat;

            if(box.texture)
                value.texture = *box.texture < textureCount ? model.textures[*box.texture] : TextureId{};
        }

        return material;
    }
} //namespace vlx::engine
