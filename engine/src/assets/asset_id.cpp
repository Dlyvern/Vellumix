#include "engine/assets/asset_id.hpp"

#include <charconv>
#include <format>
#include <random>

namespace vlx::engine::assets
{
    AssetId AssetId::generate()
    {
        std::random_device random;
        AssetId id;

        while(!id.isValid())
            id.value = (static_cast<uint64_t>(random()) << 32) | random();

        return id;
    }

    std::optional<AssetId> AssetId::fromString(std::string_view text)
    {
        AssetId id;
        const char* last = text.data() + text.size();
        const auto [end, error] = std::from_chars(text.data(), last, id.value, 16);

        if(text.size() != 16 || error != std::errc{} || end != last || !id.isValid())
            return std::nullopt;

        return id;
    }

    std::string AssetId::toString() const
    {
        return std::format("{:016x}", value);
    }
} //namespace vlx::engine::assets
