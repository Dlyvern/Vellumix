#ifndef VLX_ENGINE_ASSETS_SHARED_CORNERS_HPP
#define VLX_ENGINE_ASSETS_SHARED_CORNERS_HPP

#include "engine/assets/model_data.hpp"

#include <cstdint>
#include <span>
#include <vector>

namespace vlx::engine::assets
{
    struct OpenCorner
    {
        uint32_t vertex{0};
        uint32_t part{0};

        auto operator<=>(const OpenCorner&) const = default;
    };

    std::vector<OpenCorner> findOpenCorners(const MeshData& mesh);

    std::vector<std::vector<uint32_t>> findSharedCorners(const ModelData& model, std::span<const std::vector<OpenCorner>> openCorners);
} //namespace vlx::engine::assets

#endif //VLX_ENGINE_ASSETS_SHARED_CORNERS_HPP
