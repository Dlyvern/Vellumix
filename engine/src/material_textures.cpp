#include "material_textures.hpp"

#include "engine/assets/shader_plan.hpp"
#include "engine/scene_programs.hpp"

#include "vellumix/core/log.hpp"

#include <algorithm>
#include <filesystem>
#include <string>
#include <unordered_set>
#include <utility>

namespace vlx::engine
{
    MaterialTextures::MaterialTextures(const assets::AssetDatabase& database, const assets::ModelData& source, const assets::ImportSettings& settings, const assets::MaterialFiles& files, Purpose purpose)
        : m_database(database), m_purpose(purpose), m_originalMaterials(source.materialsData)
    {
        m_textures.reserve(source.texturesData.size());

        for(const assets::TextureRef& texture : source.texturesData)
            m_textures.push_back({texture.path, {}, texture.srgb});

        setMaterials(settings, files);
    }

    MaterialTextures::MaterialTextures(const assets::AssetDatabase& database, ReadyMaterials ready, Purpose purpose) : m_database(database), m_purpose(purpose), m_ready(std::move(ready.textures)), m_materials(std::move(ready.materials))
    {
        m_textures.reserve(m_ready.size());

        for(const ReadyTexture& texture : m_ready)
            m_textures.push_back({texture.file ? texture.file->path : std::filesystem::path(), {}, texture.srgb});
    }

    void MaterialTextures::setMaterials(const assets::ImportSettings& settings, const assets::MaterialFiles& files)
    {
        std::array<std::unordered_map<std::filesystem::path, uint32_t>, 2> indices;
        std::unordered_set<std::string> missing;

        for(uint32_t index = 0; index < m_textures.size() && !files.empty(); ++index)
        {
            const assets::TextureRef& texture = m_textures[index];

            if(!isCombined(index))
                indices[texture.srgb].emplace(m_database.findTexture(texture.path).value_or(texture.path.lexically_normal()), index);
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

            const auto [texture, isNew] = indices[srgb].try_emplace(*path, static_cast<uint32_t>(m_textures.size()));

            if(isNew)
                m_textures.push_back({*path, {}, srgb});

            return texture->second;
        };

        m_materials.clear();

        for(const assets::MaterialData& original : m_originalMaterials)
        {
            UsedMaterial& material = m_materials.emplace_back();
            material.data = original;
            material.settings = settings.getMaterial(original.name);
            material.opacity = original.getOpacity();

            if(const auto file = files.find(original.name); file != files.end())
            {
                material.source = findSource(material.settings.file);
                applyFile(file->second, findTexture, material);

                const std::optional<assets::ShaderGraph>& shader = file->second.shader;

                if(shader && m_purpose == Purpose::Preview)
                    removeNormalLook(*shader, file->second, material);

                if(shader)
                    applyShader(*shader, findTexture, material);
            }

            material.orm = findOrm(material.data, settings.specularPacking);
        }

        if(!missing.empty())
            VLX_WARN("{} textures of the material files are missing, for example {}", missing.size(), *missing.begin());
    }

    void MaterialTextures::applyFile(const assets::MaterialFile& file, const TextureSearch& findTexture, UsedMaterial& material)
    {
        constexpr uint32_t k_noTexture = assets::MaterialData::k_noTexture;

        assets::MaterialData& data = material.data;
        data.transparent = false;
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
        material.repeat = file.repeat;
        material.opacity = file.opacity;
        material.tint = file.tint;
        material.refraction = file.refraction;
        material.thickness = file.thickness;
        material.decalChanges = file.decalChanges;
        material.hasFile = true;
    }

    void MaterialTextures::removeNormalLook(const assets::ShaderGraph& shader, const assets::MaterialFile& file, UsedMaterial& material)
    {
        constexpr uint32_t k_noTexture = assets::MaterialData::k_noTexture;

        assets::MaterialData& data = material.data;

        if(file.surface != assets::AlphaMode::Mask || shader.isJoined(assets::SurfaceInput::CutOut))
            data.baseColorTexture = k_noTexture;

        data.normalTexture = k_noTexture;
        data.occlusionTexture = k_noTexture;
        data.roughnessTexture = k_noTexture;
        data.metallicTexture = k_noTexture;
        data.emissiveTexture = k_noTexture;

        data.roughness = file.roughness;
        data.metallic = file.metallic;
        data.emissive = file.glow;

        if(shader.isJoined(assets::SurfaceInput::Subsurface))
            material.settings.subsurface = 1.0f;
    }

    void MaterialTextures::applyShader(const assets::ShaderGraph& shader, const TextureSearch& findTexture, UsedMaterial& material) const
    {
        const assets::ShaderPlan plan(shader);
        material.shader = m_purpose != Purpose::Preview ? SceneProgram::makeSetup(plan, material.data.alphaMode) : plan.getSetup();

        for(const assets::ShaderPlan::Value& value : plan.getValues())
        {
            const assets::ShaderNode& node = *shader.find(value.node);
            BoxValue& box = material.boxValues.emplace_back();
            box.content = node.content;

            if(value.input)
            {
                box.value = math::Vec3(node.getInputNumber(*value.input));
                continue;
            }

            switch(node.type)
            {
                case assets::ShaderNodeType::Texture:
                    box.texture = findTexture(node.texture, node.content == assets::TextureContent::Color);
                    box.value = math::Vec3(node.content == assets::TextureContent::Color ? k_missingColor : k_missingNumber);
                    box.smallestRepeat = shader.findSmallestRepeat(node.id);
                    box.cutsHoles = material.data.alphaMode == assets::AlphaMode::Mask && shader.findCutOutTexture() == node.id;
                    break;

                case assets::ShaderNodeType::Color: box.value = node.color; break;
                case assets::ShaderNodeType::Number: box.value = math::Vec3(node.number); break;
                default: break;
            }
        }
    }

    assets::AssetId MaterialTextures::findSource(const std::optional<assets::AssetReference>& file) const
    {
        const std::optional<std::filesystem::path> path = file ? m_database.findPath(*file) : std::nullopt;
        return path ? m_database.findId(*path).value_or(assets::AssetId{}) : assets::AssetId{};
    }

    uint32_t MaterialTextures::findOrm(const assets::MaterialData& material, assets::SpecularPacking packing)
    {
        constexpr uint32_t k_noTexture = assets::MaterialData::k_noTexture;

        const uint32_t packed = material.findOrmTexture(packing);
        const bool hasOwnOcclusion = material.occlusionTexture != k_noTexture && material.occlusionTexture != packed;

        if(packed != k_noTexture && (material.hasPackedSpecular() || !hasOwnOcclusion))
            return packed;

        const Channels channels{material.occlusionTexture, material.roughnessTexture, material.metallicTexture};
        const bool hasTexture = std::ranges::any_of(channels, [this](uint32_t texture) { return texture < m_textures.size(); });
        return hasTexture ? combine(channels) : k_noTexture;
    }

    uint32_t MaterialTextures::combine(const Channels& channels)
    {
        for(const auto& [index, combined] : m_combined)
        {
            if(combined == channels)
                return static_cast<uint32_t>(index);
        }

        const size_t index = m_textures.size();
        m_combined.emplace(index, channels);
        m_textures.emplace_back();
        return static_cast<uint32_t>(index);
    }

    const std::vector<MaterialTextures::UsedMaterial>& MaterialTextures::getMaterials() const
    {
        return m_materials;
    }

    const std::vector<assets::TextureRef>& MaterialTextures::getTextures() const
    {
        return m_textures;
    }

    size_t MaterialTextures::getTextureCount() const
    {
        return m_textures.size();
    }

    assets::TextureSource MaterialTextures::getSource(size_t texture) const
    {
        if(!m_ready.empty())
            return {m_textures[texture].path, std::nullopt, m_ready[texture].file};

        const auto combined = m_combined.find(texture);

        if(combined == m_combined.end())
            return {m_textures[texture].path, std::nullopt, std::nullopt};

        assets::TextureSource source;
        source.channels.emplace();

        for(size_t channel = 0; channel < combined->second.size(); ++channel)
        {
            if(const uint32_t part = combined->second[channel]; part < m_textures.size())
                (*source.channels)[channel] = m_textures[part].path;
        }

        return source;
    }

    bool MaterialTextures::isCombined(size_t texture) const
    {
        return m_ready.empty() ? m_combined.contains(texture) : m_ready[texture].combined;
    }

    gpu::TextureTiling MaterialTextures::findTiling(size_t texture) const
    {
        return m_ready.empty() ? getSource(texture).findTiling(m_database) : m_ready[texture].tiling;
    }

    bool MaterialTextures::isAlwaysFullSize(size_t texture) const
    {
        if(m_purpose == Purpose::FarMeshes)
            return false;

        return m_ready.empty() ? getSource(texture).isAlwaysFullSize(m_database) : m_ready[texture].alwaysFullSize;
    }

    MaterialTextures::Purpose MaterialTextures::getPurpose() const
    {
        return m_purpose;
    }

    std::vector<std::optional<assets::TextureImport>> MaterialTextures::findImports() const
    {
        std::vector<std::optional<assets::TextureImport>> imports(m_textures.size());

        for(size_t index = 0; index < m_ready.size(); ++index)
        {
            if(m_ready[index].file)
                imports[index] = {.kind = m_ready[index].kind};
        }

        if(!m_ready.empty())
            return imports;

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

            if(used.settings.alphaMode.value_or(material.getSurface()) == assets::AlphaMode::Mask)
                use(material.baseColorTexture, {assets::TextureKind::Cutout, material.alphaCutoff, compressed});
            else
                use(material.baseColorTexture, {.kind = assets::TextureKind::Color, .compressed = compressed});

            use(material.emissiveTexture, {.kind = assets::TextureKind::Color, .compressed = compressed});
            use(material.normalTexture, {.kind = assets::TextureKind::Normal, .compressed = compressed});
            use(used.orm, {.kind = assets::TextureKind::Data, .compressed = compressed});

            for(const BoxValue& box : used.boxValues)
            {
                if(!box.texture)
                    continue;

                assets::TextureKind kind = assets::TextureKind::Data;

                if(box.cutsHoles)
                    kind = assets::TextureKind::Cutout;
                else if(box.content == assets::TextureContent::Color)
                    kind = assets::TextureKind::Color;
                else if(box.content == assets::TextureContent::Normal)
                    kind = assets::TextureKind::Normal;

                use(*box.texture, {.kind = kind, .alphaCutoff = box.cutsHoles ? material.alphaCutoff : 0.0f, .compressed = compressed});
            }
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

            if(imports[index]->kind == assets::TextureKind::Normal && assets::isImage(m_textures[index].path))
                imports[index]->flipGreen = m_database.getTextureSettings(m_textures[index].path).flipGreen;
        }

        return imports;
    }
} //namespace vlx::engine
