#include "assets/asset_json.hpp"

#include "json_number.hpp"

#include <chrono>
#include <fstream>
#include <system_error>
#include <thread>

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

    bool replaceFile(const std::filesystem::path& source, const std::filesystem::path& target)
    {
        constexpr int k_attempts = 20;
        constexpr std::chrono::milliseconds k_pause{10};

        for(int attempt = 1;; ++attempt)
        {
            std::error_code error;
            std::filesystem::rename(source, target, error);

            if(!error)
                return true;

            const bool isBeingRead = error == std::errc::permission_denied;

            if(!isBeingRead || attempt == k_attempts)
                return false;

            std::this_thread::sleep_for(k_pause);
        }
    }

    bool saveJson(const std::filesystem::path& path, const nlohmann::json& json)
    {
        std::filesystem::path temporary = path;
        temporary += ".tmp";

        std::ofstream stream(temporary);
        stream << json.dump(4) << '\n';
        stream.close();

        if(stream && replaceFile(temporary, path))
            return true;

        std::error_code removeError;
        std::filesystem::remove(temporary, removeError);
        return false;
    }
} //namespace vlx::engine::assets
