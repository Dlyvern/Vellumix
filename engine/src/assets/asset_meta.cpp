#include "engine/assets/asset_meta.hpp"

#include "vellumix/core/log.hpp"
#include "vellumix/core/path.hpp"

#include <nlohmann/json.hpp>

#include <exception>
#include <fstream>
#include <optional>
#include <string>

namespace vlx::engine::assets
{
    namespace
    {
        constexpr int k_formatVersion = 1;
        constexpr const char* k_automatic = "automatic";
        constexpr const char* k_off = "off";
    } //namespace

    std::filesystem::path getMetaPath(const std::filesystem::path& asset)
    {
        std::filesystem::path path = asset;
        path += k_metaExtension;
        return path;
    }

    std::string getImportSettings(const AssetMeta& meta)
    {
        nlohmann::json json = nlohmann::json::object();

        for(const auto& [name, settings] : meta.meshes)
        {
            if(settings.detailLevels == DetailLevels::Off)
                json["meshes"][name]["detailLevels"] = k_off;
        }

        return json.dump();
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

            const nlohmann::json meshes = json.value("meshes", nlohmann::json::object());

            for(const auto& [name, settings] : meshes.items())
            {
                const std::string detailLevels = settings.value("detailLevels", k_automatic);

                if(detailLevels != k_automatic && detailLevels != k_off)
                    VLX_WARN("Unknown detail levels '{}' for mesh {} in {}, use '{}' or '{}'", detailLevels, name, core::toUtf8(path), k_automatic, k_off);

                out.meshes[name].detailLevels = detailLevels == k_off ? DetailLevels::Off : DetailLevels::Automatic;
            }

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
        nlohmann::json json = nlohmann::json::parse(getImportSettings(meta));
        json["formatVersion"] = k_formatVersion;
        json["id"] = meta.id.toString();

        std::ofstream stream(path);
        stream << json.dump(4) << '\n';
        stream.close();

        if(!stream)
        {
            VLX_ERROR("Failed to write asset meta: {}", core::toUtf8(path));
            return false;
        }

        return true;
    }
} //namespace vlx::engine::assets
