#include "model_textures.hpp"

#include "engine/model_loader.hpp"
#include "engine/upload.hpp"

#include "vellumix/core/log.hpp"
#include "vellumix/core/path.hpp"

#include <algorithm>
#include <array>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <utility>

namespace vlx::engine
{
    namespace
    {
        constexpr uint32_t k_smallSide = 128;
        constexpr std::chrono::milliseconds k_showInterval{250};
        constexpr float k_missingColor = 0.2f;
    } //namespace

    ModelTextures::ModelTextures(gpu::Device& device, AssetStore& assets, core::ThreadPool& threadPool, const assets::AssetDatabase& database, const assets::ModelData& source, const assets::ImportSettings& settings, const assets::MaterialFiles& files, bool savesCombined)
        : m_device(device), m_assets(assets), m_threadPool(threadPool), m_database(database), m_cache(database.getCacheDirectory(), database.getRoot()), m_savesCombined(savesCombined), m_originalMaterials(source.materialsData), m_start(Clock::now())
    {
        m_sources.reserve(source.texturesData.size());

        for(const assets::TextureRef& texture : source.texturesData)
            m_sources.push_back({texture.path, {}, texture.srgb});

        setMaterials(settings, files);

        m_imports = findImports();
        m_smallVersions.resize(m_sources.size());

        for(size_t index = 0; index < m_sources.size(); ++index)
        {
            m_finished[index] = !m_imports[index].has_value();

            if(m_imports[index])
            {
                m_waiting.push_back(index);
                m_smallVersions[index] = m_threadPool.submit([&device = m_device, cache = m_cache, texture = getSource(index), settings = *m_imports[index], srgb = m_sources[index].srgb]
                {
                    SmallVersion small = readSmallVersion(cache, texture, settings);

                    if(!small.data.mipmaps.empty())
                        small.memory = gpu::TextureMemory::create(device, describeTexture(small.data, srgb));

                    return small;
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

            SmallVersion small = reading.get();
            m_hasAlpha[index] = small.data.format == gpu::Format::BC3Unorm;
            m_sourceBytes[index] = small.sourceBytes;
            m_totalBytes += small.sourceBytes;
            budget.spend(small.data.bytes.size());

            if(small.data.mipmaps.empty())
                continue;

            if(auto texture = uploadTexture(m_device, small.data, m_sources[index].srgb, std::move(small.memory)))
                model.textures[index] = m_assets.add(std::move(texture), assets::makeLookChecksum(small.data));
        }

        m_smallVersions.clear();
        model.materials.reserve(m_materials.size());

        for(const UsedMaterial& material : m_materials)
            model.materials.push_back(m_assets.add(makeMaterial(material, model)));

        m_lastShown = Clock::now();
        return true;
    }

    void ModelTextures::setMaterials(const assets::ImportSettings& settings, const assets::MaterialFiles& files)
    {
        std::array<std::unordered_map<std::filesystem::path, uint32_t>, 2> indices;
        std::unordered_set<std::string> missing;

        for(uint32_t index = 0; index < m_sources.size() && !files.empty(); ++index)
        {
            const assets::TextureRef& source = m_sources[index];

            if(!m_combined.contains(index))
                indices[source.srgb].emplace(m_database.findTexture(source.path).value_or(source.path.lexically_normal()), index);
        }

        const auto findTexture = [&](const std::optional<assets::AssetReference>& reference, bool srgb)
        {
            if(!reference)
                return assets::MaterialData::k_noTexture;

            const std::optional<std::filesystem::path> path = m_database.findPath(*reference);

            if(!path)
            {
                missing.insert(reference->lastPath);
                return assets::MaterialData::k_noTexture;
            }

            const auto [texture, isNew] = indices[srgb].try_emplace(*path, static_cast<uint32_t>(m_sources.size()));

            if(isNew)
                m_sources.push_back({*path, {}, srgb});

            return texture->second;
        };

        m_specularPacking = settings.specularPacking;
        m_materials.clear();

        for(const assets::MaterialData& original : m_originalMaterials)
        {
            UsedMaterial& material = m_materials.emplace_back();
            material.data = original;
            material.settings = settings.getMaterial(original.name);

            if(const auto file = files.find(original.name); file != files.end())
            {
                material.source = findSource(material.settings.file);
                applyFile(file->second, findTexture, material);
            }

            material.orm = findOrm(material.data);
        }

        if(!missing.empty())
            VLX_WARN("{} textures of the material files are missing, for example {}", missing.size(), *missing.begin());

        m_imports.resize(m_sources.size());
        m_sourceBytes.resize(m_sources.size());
        m_finished.resize(m_sources.size(), true);
        m_hasAlpha.resize(m_sources.size());
        m_longerSides.resize(m_sources.size());
    }

    void ModelTextures::applyFile(const assets::MaterialFile& file, const TextureSearch& findTexture, UsedMaterial& material)
    {
        constexpr uint32_t k_noTexture = assets::MaterialData::k_noTexture;

        assets::MaterialData& data = material.data;
        data.transparent = file.transparent;
        data.alphaMode = file.surface;
        data.alphaCutoff = file.alphaCutoff;
        data.baseColor = file.color;
        data.baseColorTexture = findTexture(file.baseColorTexture, true);
        data.normalTexture = findTexture(file.normalTexture, false);
        data.specularTexture = k_noTexture;
        data.opacityTexture = k_noTexture;

        const auto findChannel = [&](const std::optional<assets::AssetReference>& own, uint32_t& texture)
        {
            const std::optional<assets::AssetReference>& reference = own ? own : file.occlusionRoughnessMetalTexture;
            texture = findTexture(reference, false);
            return !reference || texture != k_noTexture;
        };

        findChannel(file.occlusionTexture, data.occlusionTexture);
        data.roughness = findChannel(file.roughnessTexture, data.roughnessTexture) ? file.roughness : 0.5f;
        data.metallic = findChannel(file.metallicTexture, data.metallicTexture) ? file.metallic : 0.0f;

        data.emissiveTexture = findTexture(file.glowTexture, true);
        data.emissive = file.glowTexture && data.emissiveTexture == k_noTexture ? math::Vec3(0.0f) : file.glow;

        material.settings = {.alphaMode = file.surface, .doubleSided = file.doubleSided, .subsurface = file.subsurface, .subsurfaceColor = file.subsurfaceColor, .flutter = file.flutter};
        material.occlusion = file.occlusion;
        material.hasFile = true;
    }

    uint32_t ModelTextures::findOrm(const assets::MaterialData& material)
    {
        constexpr uint32_t k_noTexture = assets::MaterialData::k_noTexture;

        const uint32_t packed = material.findOrmTexture(m_specularPacking);
        const bool hasOwnOcclusion = material.occlusionTexture != k_noTexture && material.occlusionTexture != packed;

        if(packed != k_noTexture && (material.hasPackedSpecular() || !hasOwnOcclusion))
            return packed;

        const Channels channels{material.occlusionTexture, material.roughnessTexture, material.metallicTexture};
        const bool hasTexture = std::ranges::any_of(channels, [this](uint32_t texture) { return texture < m_sources.size(); });
        return hasTexture ? combine(channels) : k_noTexture;
    }

    uint32_t ModelTextures::combine(const Channels& channels)
    {
        for(const auto& [index, combined] : m_combined)
        {
            if(combined == channels)
                return static_cast<uint32_t>(index);
        }

        const size_t index = m_sources.size();
        m_combined.emplace(index, channels);
        m_sources.emplace_back();
        return static_cast<uint32_t>(index);
    }

    assets::TextureSource ModelTextures::getSource(size_t index) const
    {
        const auto combined = m_combined.find(index);

        if(combined == m_combined.end())
            return {m_sources[index].path, std::nullopt};

        assets::TextureSource source;
        source.channels.emplace();

        for(size_t channel = 0; channel < combined->second.size(); ++channel)
        {
            if(const uint32_t texture = combined->second[channel]; texture < m_sources.size())
                (*source.channels)[channel] = m_sources[texture].path;
        }

        return source;
    }

    assets::AssetId ModelTextures::findSource(const std::optional<assets::AssetReference>& file) const
    {
        const std::optional<std::filesystem::path> path = file ? m_database.findPath(*file) : std::nullopt;
        return path ? m_database.findId(*path).value_or(assets::AssetId{}) : assets::AssetId{};
    }

    void ModelTextures::applyTo(Model& model)
    {
        restartCounting();
        model.textures.resize(m_sources.size());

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

            m_sourceBytes[index] = getSource(index).getFileBytes();
            m_totalBytes += m_sourceBytes[index];
            m_waiting.push_back(index);
        }

        for(size_t index = 0; index < m_materials.size(); ++index)
            m_assets.replace(model.materials[index], makeMaterial(m_materials[index], model));
    }

    void ModelTextures::setMaximumSize(uint32_t size)
    {
        if(size == m_maximumSize)
            return;

        restartCounting();

        std::vector<bool> isWaiting(m_sources.size());

        for(const size_t index : m_waiting)
            isWaiting[index] = true;

        for(size_t index = 0; index < m_imports.size(); ++index)
        {
            if(!m_imports[index] || isWaiting[index] || !changesWith(index, size))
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

    void ModelTextures::startReading()
    {
        while(!m_waiting.empty() && m_reading.size() < m_threadPool.getThreadCount())
        {
            const size_t index = m_waiting.front();
            m_waiting.pop_front();

            const bool saves = m_savesCombined || !m_combined.contains(index);

            assets::TextureImport settings = *m_imports[index];
            settings.maximumSize = std::min(settings.maximumSize, m_maximumSize);

            auto texture = m_threadPool.submit([&device = m_device, cache = m_cache, source = getSource(index), settings, srgb = m_sources[index].srgb, saves]
            {
                ReadTexture read{assets::ImportedTexture::load(cache, source, settings, saves), nullptr};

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
            VLX_ERROR("Failed to upload texture {}", core::toUtf8(getSource(arrived.index).getFiles().front()));
        }

        m_threadPool.submit([unneeded = std::move(imported)] {});
        m_taken.reset();
    }

    bool ModelTextures::uploadParts(TakenTexture& taken, const assets::TextureData& data, LoadBudget& budget)
    {
        if(!taken.texture)
        {
            gpu::TextureDesc desc = describeTexture(data, m_sources[taken.index].srgb);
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

        std::vector<bool> changed(m_sources.size());

        for(ArrivedTexture& arrived : m_arrived)
        {
            m_finished[arrived.index] = true;
            changed[arrived.index] = true;

            if(arrived.texture && m_imports[arrived.index])
            {
                m_assets.remove(model.textures[arrived.index]);
                model.textures[arrived.index] = m_assets.add(std::move(arrived.texture), arrived.look);
            }
        }

        m_arrived.clear();

        for(size_t index = 0; index < m_materials.size(); ++index)
        {
            const assets::MaterialData& data = m_materials[index].data;

            for(const uint32_t texture : {data.baseColorTexture, data.normalTexture, data.emissiveTexture, m_materials[index].orm})
            {
                if(texture < changed.size() && changed[texture])
                {
                    m_assets.replace(model.materials[index], makeMaterial(m_materials[index], model));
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
        for(size_t index = 0; index < m_sources.size(); ++index)
        {
            if(m_imports[index] && std::ranges::any_of(getSource(index).getFiles(), [&](const std::filesystem::path& file) { return m_database.findTexture(file) == texture; }))
                return m_imports[index];
        }

        return std::nullopt;
    }

    const std::vector<ModelTextures::UsedMaterial>& ModelTextures::getMaterials() const
    {
        return m_materials;
    }

    const std::vector<assets::TextureRef>& ModelTextures::getSources() const
    {
        return m_sources;
    }

    assets::AlphaMode ModelTextures::guessAlphaMode(const assets::MaterialData& material) const
    {
        const bool hasAlpha = material.baseColorTexture < m_sources.size() && m_hasAlpha[material.baseColorTexture];
        return hasAlpha ? assets::AlphaMode::Mask : material.alphaMode;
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

        for(const UsedMaterial& used : m_materials)
        {
            const assets::MaterialData& material = used.data;
            const bool compressed = used.settings.compressTextures;

            if(used.settings.alphaMode.value_or(material.alphaMode) == assets::AlphaMode::Mask)
                use(material.baseColorTexture, {assets::TextureKind::Cutout, material.alphaCutoff, compressed});
            else
                use(material.baseColorTexture, {.kind = assets::TextureKind::Color, .compressed = compressed});

            use(material.emissiveTexture, {.kind = assets::TextureKind::Color, .compressed = compressed});
            use(material.normalTexture, {.kind = assets::TextureKind::Normal, .compressed = compressed});
            use(used.orm, {.kind = assets::TextureKind::Data, .compressed = compressed});
        }

        for(size_t index = 0; index < imports.size(); ++index)
        {
            if(!imports[index])
                continue;

            const assets::TextureSource source = getSource(index);
            const bool wanted = imports[index]->compressed;

            imports[index]->compressed = std::ranges::all_of(source.getFiles(), [&](const std::filesystem::path& file)
            {
                return assets::isImage(file) ? m_database.getTextureSettings(file).compressed.value_or(wanted) : wanted;
            });

            imports[index]->maximumSize = source.findMaximumSize(m_database);

            if(imports[index]->kind == assets::TextureKind::Normal && assets::isImage(m_sources[index].path))
                imports[index]->flipGreen = m_database.getTextureSettings(m_sources[index].path).flipGreen;
        }

        return imports;
    }

    ModelTextures::SmallVersion ModelTextures::readSmallVersion(const assets::TextureCache& cache, const assets::TextureSource& source, const assets::TextureImport& settings)
    {
        SmallVersion small;
        small.sourceBytes = source.getFileBytes();

        const uint32_t side = std::min(k_smallSide, settings.maximumSize);
        const std::optional<assets::TextureCacheKey> key = cache.makeKey(source, settings);
        const bool isCached = key && cache.loadSmall(*key, side, small.data);

        if(!isCached && !source.channels)
            assets::loadSmallTexture(source.path, side, small.data);

        return small;
    }

    bool ModelTextures::isAllRead() const
    {
        return m_waiting.empty() && m_reading.empty() && !m_taken;
    }

    bool ModelTextures::isMissing(uint32_t texture, const Model& model) const
    {
        return texture < m_sources.size() && !m_finished[texture] && !model.textures[texture].valid();
    }

    Material ModelTextures::makeMaterial(const UsedMaterial& used, const Model& model) const
    {
        const size_t textureCount = m_sources.size();
        const assets::MaterialData& data = used.data;
        const assets::MaterialSettings& settings = used.settings;

        Material material;
        material.name = data.name;
        material.source = used.source;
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

        if(used.orm < textureCount && model.textures[used.orm].valid())
        {
            const bool isSpecular = data.hasPackedSpecular() && !m_combined.contains(used.orm);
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

        return material;
    }
} //namespace vlx::engine
