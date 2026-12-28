#include "engine/assets/asset_meta.hpp"

#include "json_number.hpp"

#include "vellumix/core/log.hpp"
#include "vellumix/core/path.hpp"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <array>
#include <cstddef>
#include <exception>
#include <fstream>
#include <optional>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>

namespace vlx::engine::assets
{
    namespace
    {
        constexpr int k_formatVersion = 1;

        template<typename T, size_t Count>
        using Options = std::array<std::pair<std::string_view, T>, Count>;

        constexpr Options<DetailLevel, 4> k_details{{{"full", DetailLevel::Full}, {"high", DetailLevel::High}, {"normal", DetailLevel::Normal}, {"low", DetailLevel::Low}}};
        constexpr Options<AlphaMode, 2> k_surfaces{{{"solid", AlphaMode::Opaque}, {"cutout", AlphaMode::Mask}}};
        constexpr Options<SpecularPacking, 2> k_packings{{{"occlusionRoughnessMetal", SpecularPacking::OcclusionRoughnessMetal}, {"ordinary", SpecularPacking::Ordinary}}};

        template<typename T, size_t Count>
        std::optional<T> readOption(const nlohmann::json& json, const char* key, const Options<T, Count>& options)
        {
            const auto found = json.find(key);

            if(found == json.end())
                return std::nullopt;

            const std::string text = found->template get<std::string>();

            for(const auto& [name, value] : options)
            {
                if(name == text)
                    return value;
            }

            VLX_WARN("Unknown import setting '{}': '{}'", key, text);
            return std::nullopt;
        }

        template<typename T, size_t Count>
        std::string_view getText(T value, const Options<T, Count>& options)
        {
            for(const auto& [name, option] : options)
            {
                if(option == value)
                    return name;
            }

            return {};
        }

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
                material.alphaMode = readOption(settings, "surface", k_surfaces);

                if(const auto doubleSided = settings.find("doubleSided"); doubleSided != settings.end())
                    material.doubleSided = doubleSided->get<bool>();

                material.compressTextures = settings.value("compressTextures", true);
                material.subsurface = std::clamp(settings.value("subsurface", 0.0f), 0.0f, 1.0f);

                const auto color = settings.value("subsurfaceColor", std::array{1.0f, 1.0f, 1.0f});
                material.subsurfaceColor = {color[0], color[1], color[2]};
                material.flutter = std::clamp(settings.value("flutter", 0.0f), 0.0f, 1.0f);
            }

            return result;
        }

        void writeImportSettings(const ImportSettings& settings, nlohmann::json& json)
        {
            if(settings.specularPacking != SpecularPacking::OcclusionRoughnessMetal)
                json["specularPacking"] = getText(settings.specularPacking, k_packings);

            for(const auto& [name, mesh] : settings.meshes)
            {
                if(mesh.detail != DetailLevel::Normal)
                    json["meshes"][name]["detail"] = getText(mesh.detail, k_details);

                if(mesh.sway > 0.0f)
                    json["meshes"][name]["sway"] = toNumber(mesh.sway);
            }

            for(const auto& [name, material] : settings.materials)
            {
                if(material.alphaMode)
                    json["materials"][name]["surface"] = getText(*material.alphaMode, k_surfaces);

                if(material.doubleSided)
                    json["materials"][name]["doubleSided"] = *material.doubleSided;

                if(!material.compressTextures)
                    json["materials"][name]["compressTextures"] = false;

                if(material.subsurface > 0.0f)
                    json["materials"][name]["subsurface"] = toNumber(material.subsurface);

                if(const math::Vec3& color = material.subsurfaceColor; color != math::Vec3(1.0f))
                    json["materials"][name]["subsurfaceColor"] = {toNumber(color.x), toNumber(color.y), toNumber(color.z)};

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

        std::filesystem::path temporary = path;
        temporary += ".tmp";

        std::ofstream stream(temporary);
        stream << json.dump(4) << '\n';
        stream.close();

        std::error_code error;

        if(stream)
            std::filesystem::rename(temporary, path, error);

        if(!stream || error)
        {
            std::error_code removeError;
            std::filesystem::remove(temporary, removeError);

            VLX_ERROR("Failed to write asset meta: {}", core::toUtf8(path));
            return false;
        }

        return true;
    }
} //namespace vlx::engine::assets
