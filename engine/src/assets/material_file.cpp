#include "engine/assets/material_file.hpp"

#include "engine/assets/file_name.hpp"

#include "assets/asset_json.hpp"
#include "assets/parallel_files.hpp"
#include "assets/shader_json.hpp"
#include "json_number.hpp"

#include "vellumix/core/log.hpp"
#include "vellumix/core/path.hpp"
#include "vellumix/core/text.hpp"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <array>
#include <exception>
#include <format>
#include <fstream>
#include <system_error>
#include <utility>
#include <vector>

namespace vlx::engine::assets
{
    namespace
    {
        constexpr int k_formatVersion = 1;

        constexpr std::array<std::pair<const char*, std::optional<AssetReference> MaterialFile::*>, 7> k_textures
        {{
            {"baseColor", &MaterialFile::baseColorTexture},
            {"normal", &MaterialFile::normalTexture},
            {"occlusionRoughnessMetal", &MaterialFile::occlusionRoughnessMetalTexture},
            {"occlusion", &MaterialFile::occlusionTexture},
            {"roughness", &MaterialFile::roughnessTexture},
            {"metallic", &MaterialFile::metallicTexture},
            {"glow", &MaterialFile::glowTexture}
        }};
    } //namespace

    void MaterialFile::setSurface(AlphaMode newSurface)
    {
        if(opacity == MaterialData::getUsualOpacity(surface))
            opacity = MaterialData::getUsualOpacity(newSurface);

        const bool hasRoughnessTexture = roughnessTexture || occlusionRoughnessMetalTexture;

        if(!hasRoughnessTexture && roughness == MaterialData::getUsualRoughness(surface))
            roughness = MaterialData::getUsualRoughness(newSurface);

        surface = newSurface;
    }

    std::vector<AssetReference> MaterialFile::getTextures() const
    {
        std::vector<AssetReference> textures;

        for(const auto& [name, texture] : k_textures)
        {
            if(const std::optional<AssetReference>& reference = this->*texture)
                textures.push_back(*reference);
        }

        if(!shader)
            return textures;

        for(const ShaderNode& node : shader->getNodes())
        {
            if(node.texture)
                textures.push_back(*node.texture);
        }

        return textures;
    }

    static bool readMaterial(const std::filesystem::path& path, MaterialFile& out)
    {
        std::ifstream stream(path);

        if(!stream)
        {
            VLX_ERROR("Failed to open material: {}", core::toUtf8(path));
            return false;
        }

        try
        {
            const nlohmann::json json = nlohmann::json::parse(stream);
            const int formatVersion = json.at("formatVersion").get<int>();

            if(formatVersion != k_formatVersion)
            {
                VLX_ERROR("Material format {} is not supported: {}", formatVersion, core::toUtf8(path));
                return false;
            }

            if(std::optional<MaterialParent> parent = readParent(json))
            {
                out = MaterialFile{.parent = std::move(parent)};
                return true;
            }

            const auto readShare = [&json](const char* key, float fallback) { return std::clamp(json.value(key, fallback), 0.0f, 1.0f); };

            MaterialFile material;
            material.surface = readOption(json, "surface", k_surfaceOptions).value_or(material.surface);
            material.alphaCutoff = readShare("alphaCutoff", material.alphaCutoff);
            material.doubleSided = json.value("doubleSided", material.doubleSided);
            material.opacity = readShare("opacity", MaterialData::getUsualOpacity(material.surface));
            material.tint = readColor(json, "tint", material.tint);
            material.refraction = std::clamp(json.value("refraction", material.refraction), k_weakestRefraction, k_strongestRefraction);
            material.thickness = std::clamp(json.value("thickness", material.thickness), 0.0f, k_largestThickness);

            if(json.value("transparent", false))
                material.surface = AlphaMode::Translucent;

            const nlohmann::json decal = json.value("decal", nlohmann::json::object());
            material.decalChanges.color = decal.value("color", material.decalChanges.color);
            material.decalChanges.normal = decal.value("normal", material.decalChanges.normal);
            material.decalChanges.roughness = decal.value("roughness", material.decalChanges.roughness);
            material.decalChanges.glow = decal.value("glow", material.decalChanges.glow);

            const auto color = json.value("color", std::array{1.0f, 1.0f, 1.0f, 1.0f});
            material.color = {color[0], color[1], color[2], color[3]};
            material.roughness = readShare("roughness", material.roughness);
            material.metallic = readShare("metallic", material.metallic);
            material.occlusion = readShare("occlusion", material.occlusion);
            material.glow = readColor(json, "glow", material.glow);

            material.subsurface = readShare("subsurface", material.subsurface);
            material.subsurfaceColor = readColor(json, "subsurfaceColor", material.subsurfaceColor);
            material.flutter = readShare("flutter", material.flutter);

            const auto repeat = json.value("repeat", std::array{1.0f, 1.0f});
            material.repeat = {std::clamp(repeat[0], k_smallestRepeat, k_largestRepeat), std::clamp(repeat[1], k_smallestRepeat, k_largestRepeat)};

            const nlohmann::json textures = json.value("textures", nlohmann::json::object());

            for(const auto& [name, texture] : k_textures)
            {
                if(const auto found = textures.find(name); found != textures.end())
                    material.*texture = readReference(*found);
            }

            material.shader = readShader(json);
            out = std::move(material);
            return true;
        }
        catch(const std::exception& error)
        {
            VLX_ERROR("Failed to read material {}: {}", core::toUtf8(path), error.what());
            return false;
        }
    }

    bool loadMaterial(const MaterialPath& path, MaterialFile& out)
    {
        MaterialFile material;

        if(!readMaterial(path.file, material))
            return false;

        if(material.parent)
        {
            MaterialFile parent;

            if(path.parent.empty() || !readMaterial(path.parent, parent) || parent.parent)
            {
                VLX_WARN("The parent of the material {} is missing, it gets a plain look: {}", core::toUtf8(path.file), material.parent->file.lastPath);
                parent = {};
            }

            material = makeChildMaterial(parent, *std::move(material.parent));
        }

        out = std::move(material);
        return true;
    }

    MaterialFile makeChildMaterial(const MaterialFile& parent, MaterialParent link)
    {
        MaterialFile child = parent;

        if(child.shader)
            link.applyTo(*child.shader);

        child.parent = std::move(link);
        return child;
    }

    std::optional<AssetReference> findParentMaterial(const std::filesystem::path& material)
    {
        std::ifstream stream(material);
        const std::string text{std::istreambuf_iterator<char>(stream), std::istreambuf_iterator<char>()};

        if(text.find("\"parent\"") == std::string::npos)
            return std::nullopt;

        const nlohmann::json json = nlohmann::json::parse(text, nullptr, false);
        const auto parent = json.find("parent");

        if(!json.is_object() || parent == json.end() || !parent->is_object())
            return std::nullopt;

        return readReference(*parent).value_or(AssetReference{});
    }

    static bool saveMaterial(const std::filesystem::path& path, const nlohmann::json& json)
    {
        if(saveJson(path, json))
            return true;

        VLX_ERROR("Failed to write material: {}", core::toUtf8(path));
        return false;
    }

    bool saveMaterial(const std::filesystem::path& path, const MaterialFile& material)
    {
        nlohmann::json json;
        json["formatVersion"] = k_formatVersion;

        if(material.parent)
        {
            writeParent(*material.parent, json);
            return saveMaterial(path, json);
        }

        json["surface"] = getOptionText(material.surface, k_surfaceOptions);
        json["alphaCutoff"] = toNumber(material.alphaCutoff);
        json["doubleSided"] = material.doubleSided;
        json["opacity"] = toNumber(material.opacity);
        json["tint"] = toJson(material.tint);
        json["refraction"] = toNumber(material.refraction);
        json["thickness"] = toNumber(material.thickness);
        json["decal"] = {{"color", material.decalChanges.color}, {"normal", material.decalChanges.normal}, {"roughness", material.decalChanges.roughness}, {"glow", material.decalChanges.glow}};

        json["color"] = {toNumber(material.color.r), toNumber(material.color.g), toNumber(material.color.b), toNumber(material.color.a)};
        json["roughness"] = toNumber(material.roughness);
        json["metallic"] = toNumber(material.metallic);
        json["occlusion"] = toNumber(material.occlusion);
        json["glow"] = toJson(material.glow);

        json["subsurface"] = toNumber(material.subsurface);
        json["subsurfaceColor"] = toJson(material.subsurfaceColor);
        json["flutter"] = toNumber(material.flutter);
        json["repeat"] = {toNumber(material.repeat.x), toNumber(material.repeat.y)};

        for(const auto& [name, texture] : k_textures)
        {
            if(const std::optional<AssetReference>& reference = material.*texture)
                writeReference(*reference, json["textures"][name]);
        }

        if(material.shader)
            writeShader(*material.shader, json);

        return saveMaterial(path, json);
    }

    MaterialFiles loadMaterials(const MaterialPaths& paths)
    {
        const std::vector<std::pair<std::string, MaterialPath>> sources(paths.begin(), paths.end());
        std::vector<std::optional<MaterialFile>> loaded(sources.size());

        forEachFileInParallel(sources.size(), [&](size_t i)
        {
            MaterialFile file;

            if(loadMaterial(sources[i].second, file))
                loaded[i] = std::move(file);
        });

        MaterialFiles files;

        for(size_t i = 0; i < sources.size(); ++i)
        {
            if(loaded[i])
                files.emplace(sources[i].first, std::move(*loaded[i]));
        }

        return files;
    }

    std::string suggestMaterialName(const std::filesystem::path& folder, std::string_view wanted)
    {
        for(int number = 1;; ++number)
        {
            std::string name = number == 1 ? std::string(wanted) : std::format("{} {}", wanted, number);
            std::error_code error;

            if(!std::filesystem::exists(folder / core::fromUtf8(name + std::string(k_materialExtension)), error))
                return name;
        }
    }

    std::optional<std::filesystem::path> makeMaterialPath(const std::filesystem::path& folder, std::string_view name)
    {
        name = core::trim(name);

        if(name.ends_with(k_materialExtension))
            name.remove_suffix(k_materialExtension.size());

        if(name.empty() || toFileName(name) != name)
            return std::nullopt;

        return folder / core::fromUtf8(std::string(name) + std::string(k_materialExtension));
    }

    std::string suggestMaterialFolder(const std::filesystem::path& model, const ImportSettings& settings)
    {
        const bool hasOwnFiles = std::ranges::any_of(settings.materials, [](const auto& material) { return material.second.file.has_value(); });
        std::error_code error;

        if(hasOwnFiles || !std::filesystem::exists(model.parent_path() / k_materialFolder, error))
            return std::string(k_materialFolder);

        return std::format("{}/{}", k_materialFolder, toFileName(core::toUtf8(model.stem())));
    }

    std::optional<std::filesystem::path> findMaterialFolder(const std::filesystem::path& root, const std::filesystem::path& modelFolder, std::string_view text)
    {
        constexpr std::string_view k_slashes = "/\\";

        text = core::trim(text);

        const bool startsAtRoot = text.starts_with('/') || text.starts_with('\\');
        std::filesystem::path folder = startsAtRoot ? root : modelFolder;

        for(size_t start = 0; start < text.size();)
        {
            const size_t end = std::min(text.find_first_of(k_slashes, start), text.size());
            const std::string_view part = text.substr(start, end - start);
            start = end + 1;

            if(part.empty())
                continue;

            if(toFileName(part) != part)
                return std::nullopt;

            folder /= core::fromUtf8(part);
        }

        return folder;
    }
} //namespace vlx::engine::assets
