#ifndef VLX_ENGINE_ASSETS_ASSET_ID_HPP
#define VLX_ENGINE_ASSETS_ASSET_ID_HPP

#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <string_view>

namespace vlx::engine::assets
{
    struct AssetId
    {
        uint64_t value{0};

        static AssetId generate();
        static std::optional<AssetId> fromString(std::string_view text);

        std::string toString() const;
        bool isValid() const { return value != 0; }

        bool operator==(const AssetId&) const = default;
    };
} //namespace vlx::engine::assets

template <>
struct std::hash<vlx::engine::assets::AssetId>
{
    size_t operator()(const vlx::engine::assets::AssetId& id) const noexcept
    {
        return std::hash<uint64_t>{}(id.value);
    }
};

#endif //VLX_ENGINE_ASSETS_ASSET_ID_HPP
