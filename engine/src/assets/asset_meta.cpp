#include "engine/assets/asset_meta.hpp"

#include "assets/asset_json.hpp"
#include "json_number.hpp"

#include "vellumix/core/log.hpp"
#include "vellumix/core/path.hpp"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <exception>
#include <fstream>
#include <optional>
#include <string>

namespace vlx::engine::assets
{
    namespace
    {
        constexpr int k_formatVersion = 1;

        constexpr JsonOptions<DetailLevel, 4> k_details{{{"full", DetailLevel::Full}, {"high", DetailLevel::High}, {"normal", DetailLevel::Normal}, {"low", DetailLevel::Low}}};
        constexpr JsonOptions<SpecularPacking, 2> k_packings{{{"occlusionRoughnessMetal", SpecularPacking::OcclusionRoughnessMetal}, {"ordinary", SpecularPacking::Ordinary}}};
        constexpr JsonOptions<gpu::TextureTiling, 4> k_tilings{{{"repeat", gpu::TextureTiling::Repeat}, {"onlySideways", gpu::TextureTiling::OnlySideways}, {"onlyUpDown", gpu::TextureTiling::OnlyUpDown}, {"off", gpu::TextureTiling::Off}}};

        ImportSettings readImportSettings(const nlohmann::json& json)
        {
            ImportSettings result;
            result.specularPacking = readOption(json, "specularPacking", k_packings).value_or(SpecularPacking::OcclusionRoughnessMetal);

            const nlohmann::json meshes = json.value("meshes", nlohmann::json::object());

            for(const auto& [name, settings] : meshes.items())
            {
                const bool hadLevelsOff = settings.value("detailLevels", "") == "off";
                const std::optional<DetailLevel> detail = readOption(settings, "detail", k_details);

                MeshSettings& mesh = result.meshes[name];
                mesh.detail = detail.value_or(hadLevelsOff ? DetailLevel::Full : DetailLevel::Normal);
                mesh.sway = std::clamp(settings.value("sway", 0.0f), 0.0f, 1.0f);
            }

            const nlohmann::json materials = json.value("materials", nlohmann::json::object());

            for(const auto& [name, settings] : materials.items())
            {
                MaterialSettings& material = result.materials[name];
                material.file = readReference(settings);
                material.alphaMode = readOption(settings, "surface", k_surfaceOptions);

                if(const auto doubleSided = settings.find("doubleSided"); doubleSided != settings.end())
                    material.doubleSided = doubleSided->get<bool>();

                material.compressTextures = settings.value("compressTextures", true);
                material.subsurface = std::clamp(settings.value("subsurface", 0.0f), 0.0f, 1.0f);
                material.subsurfaceColor = readColor(settings, "subsurfaceColor", math::Vec3(1.0f));
                material.flutter = std::clamp(settings.value("flutter", 0.0f), 0.0f, 1.0f);
            }

            return result;
        }

        void writeImportSettings(const ImportSettings& settings, nlohmann::json& json)
        {
            if(settings.specularPacking != SpecularPacking::OcclusionRoughnessMetal)
                json["specularPacking"] = getOptionText(settings.specularPacking, k_packings);

            for(const auto& [name, mesh] : settings.meshes)
            {
                if(mesh.detail != DetailLevel::Normal)
                    json["meshes"][name]["detail"] = getOptionText(mesh.detail, k_details);

                if(mesh.sway > 0.0f)
                    json["meshes"][name]["sway"] = toNumber(mesh.sway);
            }

            for(const auto& [name, material] : settings.materials)
            {
                if(material.file)
                    writeReference(*material.file, json["materials"][name]);

                if(material.alphaMode)
                    json["materials"][name]["surface"] = getOptionText(*material.alphaMode, k_surfaceOptions);

                if(material.doubleSided)
                    json["materials"][name]["doubleSided"] = *material.doubleSided;

                if(!material.compressTextures)
                    json["materials"][name]["compressTextures"] = false;

                if(material.subsurface > 0.0f)
                    json["materials"][name]["subsurface"] = toNumber(material.subsurface);

                if(material.subsurfaceColor != math::Vec3(1.0f))
                    json["materials"][name]["subsurfaceColor"] = toJson(material.subsurfaceColor);

                if(material.flutter > 0.0f)
                    json["materials"][name]["flutter"] = toNumber(material.flutter);
            }
        }
    } //namespace

    MeshSettings ImportSettings::getMesh(const std::string& name) const
    {
        const auto found = meshes.find(name);
        return found != meshes.end() ? found->second : MeshSettings{};
    }

    MaterialSettings ImportSettings::getMaterial(const std::string& name) const
    {
        const auto found = materials.find(name);
        return found != materials.end() ? found->second : MaterialSettings{};
    }

    std::filesystem::path getMetaPath(const std::filesystem::path& asset)
    {
        std::filesystem::path path = asset;
        path += k_metaExtension;
        return path;
    }

    bool loadAssetMeta(const std::filesystem::path& path, AssetMeta& out)
    {
        std::ifstream stream(path);

        if(!stream)
        {
            VLX_ERROR("Failed to open asset meta: {}", core::toUtf8(path));
            return false;
        }

        try
        {
            const nlohmann::json json = nlohmann::json::parse(stream);
            const int formatVersion = json.at("formatVersion").get<int>();

            if(formatVersion != k_formatVersion)
            {
                VLX_ERROR("Asset meta format {} is not supported: {}", formatVersion, core::toUtf8(path));
                return false;
            }

            const std::optional<AssetId> id = AssetId::fromString(json.at("id").get<std::string>());

            if(!id)
            {
                VLX_ERROR("Invalid asset id in {}", core::toUtf8(path));
                return false;
            }

            out.id = *id;
            out.importSettings = readImportSettings(json);
            out.needsImport = json.value("needsImport", false);

            const auto compressed = json.find("compressed");
            out.textureSettings.compressed = compressed != json.end() ? std::optional(compressed->get<bool>()) : std::nullopt;
            out.textureSettings.flipGreen = json.value("flipGreen", false);
            out.textureSettings.maximumSize = std::max(json.value("maximumSize", k_fullSize), 1u);
            out.textureSettings.tiling = readOption(json, "tiling", k_tilings).value_or(gpu::TextureTiling::Repeat);
            out.textureSettings.alwaysFullSize = json.value("alwaysFullSize", false);
            return true;
        }
        catch(const std::exception& error)
        {
            VLX_ERROR("Failed to read asset meta {}: {}", core::toUtf8(path), error.what());
            return false;
        }
    }

    bool saveAssetMeta(const std::filesystem::path& path, const AssetMeta& meta)
    {
        nlohmann::json json;
        json["formatVersion"] = k_formatVersion;
        json["id"] = meta.id.toString();

        if(meta.needsImport)
            json["needsImport"] = true;

        writeImportSettings(meta.importSettings, json);

        if(meta.textureSettings.compressed)
            json["compressed"] = *meta.textureSettings.compressed;

        if(meta.textureSettings.flipGreen)
            json["flipGreen"] = true;

        if(meta.textureSettings.maximumSize != k_fullSize)
            json["maximumSize"] = meta.textureSettings.maximumSize;

        if(meta.textureSettings.tiling != gpu::TextureTiling::Repeat)
            json["tiling"] = getOptionText(meta.textureSettings.tiling, k_tilings);

        if(meta.textureSettings.alwaysFullSize)
            json["alwaysFullSize"] = true;

        if(saveJson(path, json))
            return true;

        VLX_ERROR("Failed to write asset meta: {}", core::toUtf8(path));
        return false;
    }
} //namespace vlx::engine::assets
