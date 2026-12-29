#ifndef VLX_ENGINE_ASSETS_ASSET_REFERENCE_HPP
#define VLX_ENGINE_ASSETS_ASSET_REFERENCE_HPP

#include "engine/assets/asset_id.hpp"

#include <string>

namespace vlx::engine::assets
{
    struct AssetReference
    {
        AssetId asset;
        std::string lastPath;

        bool operator==(const AssetReference&) const = default;
    };
} //namespace vlx::engine::assets

#endif //VLX_ENGINE_ASSETS_ASSET_REFERENCE_HPP
