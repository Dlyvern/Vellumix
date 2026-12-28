#include "model_textures.hpp"

#include "engine/model_loader.hpp"
#include "engine/upload.hpp"

#include "vellumix/core/log.hpp"
#include "vellumix/core/path.hpp"

#include <algorithm>
#include <array>
#include <utility>

namespace vlx::engine
{
    namespace
    {
        constexpr uint32_t k_smallSide = 128;
        constexpr std::chrono::milliseconds k_showInterval{250};
        constexpr float k_missingColor = 0.2f;
    } //namespace

    ModelTextures::ModelTextures(gpu::Device& device, AssetStore& assets, core::ThreadPool& threadPool, const assets::TextureCache& cache, const assets::ModelData& source, const assets::ImportSettings& settings)
        : m_device(device), m_assets(assets), m_threadPool(threadPool), m_cache(cache), m_materials(source.materialsData), m_settings(settings), m_start(Clock::now())
    {
        const size_t count = source.texturesData.size();

        m_sources.reserve(count);
        m_smallVersions.resize(count);
        m_sourceBytes.resize(count);
        m_finished.resize(count);
        m_hasAlpha.resize(count);

        for(const assets::TextureRef& texture : source.texturesData)
            m_sources.push_back({texture.path, {}, texture.srgb});

        m_imports = findImports();

        for(size_t index = 0; index < count; ++index)
        {
            m_finished[index] = !m_imports[index].has_value();

            if(m_imports[index])
            {
                m_waiting.push_back(index);
                m_smallVersions[index] = m_threadPool.submit([cache = m_cache, path = m_sources[index].path, settings = *m_imports[index]]
                {
                    return readSmallVersion(cache, path, settings);
                });
            }
        }
    }

    bool ModelTextures::addSmallVersions(Model& model, LoadBudget& budget)
    {
        model.textures.resize(m_sources.size());

        for(; m_nextSmallVersion < m_smallVersions.size(); ++m_nextSmallVersion)
        {
            const size_t index = m_nextSmallVersion;
            std::future<SmallVersion>& reading = m_smallVersions[index];

            if(!reading.valid())
                continue;

            if(budget.isSpent() || (!budget.isUnlimited() && reading.wait_for(std::chrono::seconds(0)) != std::future_status::ready))
                return false;

            const SmallVersion small = reading.get();
            m_hasAlpha[index] = small.data.format == gpu::Format::BC3Unorm;
            m_sourceBytes[index] = small.sourceBytes;
            m_totalBytes += small.sourceBytes;
            budget.spend(small.data.bytes.size());

            if(small.data.mipmaps.empty())
                continue;

            if(auto texture = uploadTexture(m_device, small.data, m_sources[index].srgb))
                model.textures[index] = m_assets.add(std::move(texture));
        }

        m_smallVersions.clear();
        model.materials.reserve(m_materials.size());

        for(const assets::MaterialData& material : m_materials)
            model.materials.push_back(m_assets.add(makeMaterial(material, model)));

        m_lastShown = Clock::now();
        return true;
    }

    void ModelTextures::changeSettings(const assets::ImportSettings& settings, Model& model)
    {
        if(isComplete())
        {
            m_start = Clock::now();
            m_loadedCount = 0;
            m_cachedCount = 0;
            m_loadedBytes = 0;
            m_totalBytes = 0;
            m_readBytes = 0;
        }

        m_settings = settings;

        const std::vector<std::optional<assets::TextureImport>> previous = std::exchange(m_imports, findImports());

        for(size_t index = 0; index < m_imports.size(); ++index)
        {
            if(m_imports[index] == previous[index])
                continue;

            std::erase(m_waiting, index);
            m_finished[index] = !m_imports[index].has_value();

            if(!m_imports[index])
            {
                m_assets.remove(model.textures[index]);
                model.textures[index] = {};
                continue;
            }

            if(const std::optional<assets::FileStamp> stamp = assets::readFileStamp(m_sources[index].path))
                m_sourceBytes[index] = stamp->size;

            m_totalBytes += m_sourceBytes[index];
            m_waiting.push_back(index);
        }

        for(size_t index = 0; index < m_materials.size(); ++index)
            m_assets.replace(model.materials[index], makeMaterial(m_materials[index], model));
    }

    void ModelTextures::startReading()
    {
        while(!m_waiting.empty() && m_reading.size() < m_threadPool.getThreadCount())
        {
            const size_t index = m_waiting.front();
            m_waiting.pop_front();

            auto texture = m_threadPool.submit([cache = m_cache, path = m_sources[index].path, settings = *m_imports[index]]
            {
                return importTexture(cache, path, settings);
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

        m_taken = TakenTexture{next.index, next.texture.get()};
        m_readBytes += m_sourceBytes[next.index];

        m_reading.pop_front();
        startReading();

        return m_taken->texture ? m_taken->texture->data.bytes.size() : 0;
    }

    void ModelTextures::uploadTaken()
    {
        if(!m_taken)
            return;

        ArrivedTexture& arrived = m_arrived.emplace_back();
        arrived.index = m_taken->index;

        if(const std::optional<ImportedTexture>& imported = m_taken->texture)
        {
            const assets::TextureRef& source = m_sources[arrived.index];
            arrived.texture = uploadTexture(m_device, imported->data, source.srgb);

            if(arrived.texture)
            {
                m_hasAlpha[arrived.index] = imported->data.format == gpu::Format::BC3Unorm;
                m_loadedBytes += imported->data.bytes.size();
                m_cachedCount += imported->cached;
                ++m_loadedCount;
            }
            else
            {
                VLX_ERROR("Failed to upload texture {}", core::toUtf8(source.path));
            }
        }

        m_taken.reset();
    }

    void ModelTextures::showArrived(Model& model)
    {
        if(m_arrived.empty() || (!isAllRead() && Clock::now() - m_lastShown < k_showInterval))
            return;

        std::vector<bool> changed(m_sources.size());

        for(ArrivedTexture& arrived : m_arrived)
        {
            m_finished[arrived.index] = true;
            changed[arrived.index] = true;

            if(arrived.texture && m_imports[arrived.index])
            {
                m_assets.remove(model.textures[arrived.index]);
                model.textures[arrived.index] = m_assets.add(std::move(arrived.texture));
            }
        }

        m_arrived.clear();

        for(size_t index = 0; index < m_materials.size(); ++index)
        {
            const assets::MaterialData& material = m_materials[index];

            for(const uint32_t texture : getTextures(material))
            {
                if(texture < changed.size() && changed[texture])
                {
                    m_assets.replace(model.materials[index], makeMaterial(material, model));
                    break;
                }
            }
        }

        m_lastShown = Clock::now();
    }

    bool ModelTextures::isComplete() const
    {
        return isAllRead() && m_arrived.empty();
    }

    bool ModelTextures::hasMissing(const Model& model) const
    {
        for(uint32_t index = 0; index < m_sources.size(); ++index)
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
        return m_readBytes;
    }

    void ModelTextures::logResult(const std::filesystem::path& path) const
    {
        const double milliseconds = std::chrono::duration<double, std::milli>(Clock::now() - m_start).count();

        VLX_INFO("Textures of {}: {} loaded ({} from the import cache), {:.1f} MB, complete after {:.1f} ms",
            core::toUtf8(path.filename()), m_loadedCount, m_cachedCount, m_loadedBytes / (1024.0 * 1024.0), milliseconds);
    }

    const std::vector<assets::MaterialData>& ModelTextures::getMaterials() const
    {
        return m_materials;
    }

    assets::AlphaMode ModelTextures::guessAlphaMode(const assets::MaterialData& material) const
    {
        const bool hasAlpha = material.baseColorTexture < m_sources.size() && m_hasAlpha[material.baseColorTexture];
        return hasAlpha ? assets::AlphaMode::Mask : material.alphaMode;
    }

    bool ModelTextures::canCompress(const assets::MaterialData& material) const
    {
        return std::ranges::any_of(getTextures(material), [this](uint32_t texture) { return texture < m_sources.size() && assets::isImage(m_sources[texture].path); });
    }

    bool ModelTextures::hasPackedSpecular() const
    {
        return std::ranges::any_of(m_materials, canUseSpecular);
    }

    bool ModelTextures::canUseSpecular(const assets::MaterialData& material)
    {
        constexpr uint32_t none = assets::MaterialData::k_noTexture;
        return material.specularTexture != none && material.metallicTexture == none && material.roughnessTexture == none;
    }

    uint32_t ModelTextures::findOrmTexture(const assets::MaterialData& material) const
    {
        constexpr uint32_t none = assets::MaterialData::k_noTexture;

        if(material.roughnessTexture != none && material.roughnessTexture == material.metallicTexture)
            return material.roughnessTexture;

        const bool isPacked = m_settings.specularPacking == assets::SpecularPacking::OcclusionRoughnessMetal;
        return isPacked && canUseSpecular(material) ? material.specularTexture : none;
    }

    std::array<uint32_t, 4> ModelTextures::getTextures(const assets::MaterialData& material) const
    {
        return {material.baseColorTexture, material.normalTexture, material.emissiveTexture, findOrmTexture(material)};
    }

    std::vector<std::optional<assets::TextureImport>> ModelTextures::findImports() const
    {
        std::vector<std::optional<assets::TextureImport>> imports(m_sources.size());

        const auto use = [&imports](uint32_t texture, const assets::TextureImport& wanted)
        {
            if(texture >= imports.size())
                return;

            std::optional<assets::TextureImport>& import = imports[texture];
            const bool compressed = wanted.compressed && (!import || import->compressed);

            if(!import || import->kind < wanted.kind)
                import = wanted;

            import->compressed = compressed;
        };

        for(const assets::MaterialData& material : m_materials)
        {
            const assets::MaterialSettings settings = m_settings.getMaterial(material.name);
            const bool compressed = settings.compressTextures;

            if(settings.alphaMode.value_or(material.alphaMode) == assets::AlphaMode::Mask)
                use(material.baseColorTexture, {assets::TextureKind::Cutout, material.alphaCutoff, compressed});
            else
                use(material.baseColorTexture, {.kind = assets::TextureKind::Color, .compressed = compressed});

            use(material.emissiveTexture, {.kind = assets::TextureKind::Color, .compressed = compressed});
            use(material.normalTexture, {.kind = assets::TextureKind::Normal, .compressed = compressed});
            use(findOrmTexture(material), {.kind = assets::TextureKind::Data, .compressed = compressed});
        }

        return imports;
    }

    ModelTextures::SmallVersion ModelTextures::readSmallVersion(const assets::TextureCache& cache, const std::filesystem::path& path, const assets::TextureImport& settings)
    {
        SmallVersion small;

        if(const std::optional<assets::FileStamp> stamp = assets::readFileStamp(path))
            small.sourceBytes = stamp->size;

        const std::optional<assets::TextureCacheKey> key = cache.makeKey(path, settings);

        if(!key || !cache.loadSmall(*key, k_smallSide, small.data))
            assets::loadSmallTexture(path, k_smallSide, small.data);

        return small;
    }

    std::optional<ModelTextures::ImportedTexture> ModelTextures::importTexture(const assets::TextureCache& cache, const std::filesystem::path& path, const assets::TextureImport& settings)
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

        imported.data = assets::TextureCompressor(settings).convert(imported.data);

        if(key)
            cache.save(*key, imported.data);

        return imported;
    }

    bool ModelTextures::isAllRead() const
    {
        return m_waiting.empty() && m_reading.empty() && !m_taken;
    }

    bool ModelTextures::isMissing(uint32_t texture, const Model& model) const
    {
        return texture < m_sources.size() && !m_finished[texture] && !model.textures[texture].valid();
    }

    Material ModelTextures::makeMaterial(const assets::MaterialData& data, const Model& model) const
    {
        const size_t textureCount = m_sources.size();
        const assets::MaterialSettings settings = m_settings.getMaterial(data.name);

        Material material;
        material.name = data.name;
        material.baseColorFactor = data.baseColor;
        material.transparent = data.transparent;
        material.alphaMode = settings.alphaMode.value_or(guessAlphaMode(data));
        material.alphaCutoff = data.alphaCutoff;
        material.doubleSided = settings.doubleSided.value_or(material.alphaMode == assets::AlphaMode::Mask);
        material.subsurface = settings.subsurface;
        material.subsurfaceColor = settings.subsurfaceColor;
        material.flutter = settings.flutter;

        if(data.baseColorTexture < textureCount)
        {
            material.baseColor = model.textures[data.baseColorTexture];

            if(isMissing(data.baseColorTexture, model))
            {
                const float alpha = material.alphaMode == assets::AlphaMode::Mask ? 0.0f : data.baseColor.a;
                material.baseColorFactor = math::Vec4(math::Vec3(data.baseColor) * k_missingColor, alpha);
            }
        }

        if(data.normalTexture < textureCount)
            material.normal = model.textures[data.normalTexture];

        if(data.emissiveTexture < textureCount)
            material.emissive = model.textures[data.emissiveTexture];

        if(material.emissive.valid() || data.emissiveTexture == assets::MaterialData::k_noTexture)
            material.emissiveColor = data.emissive;

        const uint32_t orm = findOrmTexture(data);

        if(orm < textureCount && !isMissing(orm, model))
        {
            material.orm = model.textures[orm];
            material.metallic = 1.0f;
            material.roughness = 1.0f;
            material.occlusionStrength = data.occlusionTexture == orm ? 1.0f : 0.0f;
        }
        else
        {
            material.metallic = data.metallicTexture != assets::MaterialData::k_noTexture ? 0.0f : data.metallic;
            material.roughness = data.roughnessTexture != assets::MaterialData::k_noTexture ? 0.5f : data.roughness;
        }

        return material;
    }
} //namespace vlx::engine
