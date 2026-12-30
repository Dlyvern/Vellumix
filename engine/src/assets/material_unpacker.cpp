#include "assets/material_unpacker.hpp"

#include "engine/assets/file_name.hpp"
#include "engine/assets/texture_data.hpp"

#include "assets/texture_finder.hpp"

#include "vellumix/core/path.hpp"
#include "vellumix/core/text.hpp"

#include <array>
#include <format>
#include <system_error>
#include <utility>

namespace vlx::engine::assets
{
    MaterialUnpacker::MaterialUnpacker(const std::filesystem::path& root, const std::filesystem::path& model, std::filesystem::path folder, const ImportSettings& settings, CreatedFiles& created)
        : m_root(findRealPath(root)), m_modelFolder(findRealPath(model.parent_path())), m_folder(std::move(folder)), m_settings(settings), m_created(created)
    {

    }

    void MaterialUnpacker::skip(const std::filesystem::path& file)
    {
        m_usedFiles.insert(toKey(file));
    }

    std::optional<AssetReference> MaterialUnpacker::unpack(const MaterialData& material, AlphaMode surface, std::span<const TextureRef> textures)
    {
        const std::filesystem::path file = chooseFile(material.name);
        std::error_code error;

        if(!std::filesystem::exists(file, error))
        {
            if(!m_created.createFolder(m_folder))
                return std::nullopt;

            m_created.add(file);

            if(!saveMaterial(file, makeFile(material, surface, textures)))
                return std::nullopt;
        }

        return AssetReference{getOrCreateId(file, true), core::toUtf8(findRealPath(file).lexically_relative(m_root).generic_u8string())};
    }

    std::filesystem::path MaterialUnpacker::findRealPath(const std::filesystem::path& path)
    {
        std::error_code error;
        std::filesystem::path real = std::filesystem::weakly_canonical(path, error);
        return error ? path.lexically_normal() : real;
    }

    std::string MaterialUnpacker::toKey(const std::filesystem::path& file)
    {
        return core::toLower(core::toUtf8(file.lexically_normal()));
    }

    std::filesystem::path MaterialUnpacker::chooseFile(const std::string& name)
    {
        std::string fileName = toFileName(name);

        if(fileName.empty())
            fileName = "Material";

        for(int number = 1;; ++number)
        {
            const std::string numberedName = number == 1 ? fileName : std::format("{} {}", fileName, number);
            std::filesystem::path file = m_folder / core::fromUtf8(numberedName + std::string(k_materialExtension));

            if(m_usedFiles.insert(toKey(file)).second)
                return file;
        }
    }

    MaterialFile MaterialUnpacker::makeFile(const MaterialData& material, AlphaMode surface, std::span<const TextureRef> textures)
    {
        const MaterialSettings settings = m_settings.getMaterial(material.name);
        const uint32_t orm = material.findOrmTexture(m_settings.specularPacking);
        const bool hasOrm = orm != MaterialData::k_noTexture;

        const auto describe = [&](uint32_t texture) -> std::optional<AssetReference>
        {
            return texture < textures.size() ? std::optional(describeTexture(textures[texture].path, settings.compressTextures)) : std::nullopt;
        };

        MaterialFile file;
        file.surface = settings.alphaMode.value_or(surface);
        file.alphaCutoff = material.alphaCutoff;
        file.doubleSided = settings.doubleSided.value_or(file.surface != AlphaMode::Opaque);
        file.opacity = material.getOpacity();

        file.color = material.baseColor;
        file.glow = material.emissive;

        file.roughness = hasOrm ? 1.0f : material.roughness;
        file.metallic = hasOrm ? 1.0f : material.metallic;

        if(material.occlusionTexture != orm)
        {
            const bool isSpecular = hasOrm && material.hasPackedSpecular();
            file.occlusionTexture = isSpecular ? std::nullopt : describe(material.occlusionTexture);
            file.occlusion = hasOrm && !file.occlusionTexture ? 0.0f : 1.0f;
        }

        if(!hasOrm)
        {
            file.roughnessTexture = describe(material.roughnessTexture);
            file.metallicTexture = describe(material.metallicTexture);
        }

        file.subsurface = settings.subsurface;
        file.subsurfaceColor = settings.subsurfaceColor;
        file.flutter = settings.flutter;

        file.baseColorTexture = describe(material.baseColorTexture);
        file.normalTexture = describe(material.normalTexture);
        file.occlusionRoughnessMetalTexture = describe(orm);
        file.glowTexture = describe(material.emissiveTexture);
        return file;
    }

    AssetReference MaterialUnpacker::describeTexture(const std::filesystem::path& texture, bool compressed)
    {
        const std::filesystem::path file = findRealPath(texture);
        std::error_code error;

        if(!std::filesystem::is_regular_file(file, error))
        {
            const std::filesystem::path name = TextureFinder::chooseNames(std::array{core::toUtf8(texture)}).front();
            return {{}, core::toUtf8((m_modelFolder / "textures" / name).lexically_relative(m_root).generic_u8string())};
        }

        const std::filesystem::path relative = file.lexically_relative(m_root);

        if(relative.empty() || *relative.begin() == "..")
            return {{}, core::toUtf8(file.generic_u8string())};

        return {getOrCreateId(file, compressed), core::toUtf8(relative.generic_u8string())};
    }

    AssetId MaterialUnpacker::getOrCreateId(const std::filesystem::path& asset, bool compressed)
    {
        const std::filesystem::path metaPath = getMetaPath(asset);
        std::error_code error;

        AssetMeta meta;
        const bool isNew = !std::filesystem::exists(metaPath, error);

        if(!isNew && !loadAssetMeta(metaPath, meta))
            return {};

        if(isNew)
            meta.id = AssetId::generate();

        const bool changesCompression = !compressed && isImage(asset) && !meta.textureSettings.compressed;

        if(changesCompression)
            meta.textureSettings.compressed = false;

        if((isNew || changesCompression) && !saveAssetMeta(metaPath, meta))
            return {};

        if(isNew)
            m_created.add(metaPath);

        return meta.id;
    }
} //namespace vlx::engine::assets
