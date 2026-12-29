#include "assets/asset_json.hpp"

#include "json_number.hpp"

#include <fstream>
#include <system_error>

namespace vlx::engine::assets
{
    math::Vec3 readColor(const nlohmann::json& json, const char* key, const math::Vec3& fallback)
    {
        const auto color = json.value(key, std::array{fallback.x, fallback.y, fallback.z});
        return {color[0], color[1], color[2]};
    }

    nlohmann::json toJson(const math::Vec3& color)
    {
        return {toNumber(color.x), toNumber(color.y), toNumber(color.z)};
    }

    std::optional<AssetReference> readReference(const nlohmann::json& json)
    {
        AssetReference reference;
        reference.asset = AssetId::fromString(json.value("asset", "")).value_or(AssetId{});
        reference.lastPath = json.value("lastPath", "");

        if(!reference.asset.isValid() && reference.lastPath.empty())
            return std::nullopt;

        return reference;
    }

    void writeReference(const AssetReference& reference, nlohmann::json& json)
    {
        if(reference.asset.isValid())
            json["asset"] = reference.asset.toString();

        json["lastPath"] = reference.lastPath;
    }

    bool saveJson(const std::filesystem::path& path, const nlohmann::json& json)
    {
        std::filesystem::path temporary = path;
        temporary += ".tmp";

        std::ofstream stream(temporary);
        stream << json.dump(4) << '\n';
        stream.close();

        std::error_code error;

        if(stream)
            std::filesystem::rename(temporary, path, error);

        if(stream && !error)
            return true;

        std::error_code removeError;
        std::filesystem::remove(temporary, removeError);
        return false;
    }
} //namespace vlx::engine::assets
