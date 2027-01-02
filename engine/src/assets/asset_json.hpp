#ifndef VLX_ENGINE_ASSETS_ASSET_JSON_HPP
#define VLX_ENGINE_ASSETS_ASSET_JSON_HPP

#include "engine/assets/asset_reference.hpp"
#include "engine/assets/material_data.hpp"

#include "vellumix/core/log.hpp"
#include "vellumix/math/math.hpp"

#include <nlohmann/json.hpp>

#include <array>
#include <cstddef>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

namespace vlx::engine::assets
{
    template<typename T, size_t Count>
    using JsonOptions = std::array<std::pair<std::string_view, T>, Count>;

    inline constexpr JsonOptions<AlphaMode, 4> k_surfaceOptions{{{"solid", AlphaMode::Opaque}, {"cutout", AlphaMode::Mask}, {"translucent", AlphaMode::Translucent}, {"decal", AlphaMode::Decal}}};

    template<typename T, size_t Count>
    std::optional<T> readOption(const nlohmann::json& json, const char* key, const JsonOptions<T, Count>& options)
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

        VLX_WARN("Unknown value for '{}': '{}'", key, text);
        return std::nullopt;
    }

    template<typename T, size_t Count>
    std::string_view getOptionText(T value, const JsonOptions<T, Count>& options)
    {
        for(const auto& [name, option] : options)
        {
            if(option == value)
                return name;
        }

        return {};
    }

    math::Vec3 readColor(const nlohmann::json& json, const char* key, const math::Vec3& fallback);
    nlohmann::json toJson(const math::Vec3& color);

    std::optional<AssetReference> readReference(const nlohmann::json& json);
    void writeReference(const AssetReference& reference, nlohmann::json& json);

    bool replaceFile(const std::filesystem::path& source, const std::filesystem::path& target);
    bool saveJson(const std::filesystem::path& path, const nlohmann::json& json);
} //namespace vlx::engine::assets

#endif //VLX_ENGINE_ASSETS_ASSET_JSON_HPP
