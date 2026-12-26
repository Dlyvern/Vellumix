#ifndef VLX_ENGINE_COMPONENTS_MISSING_MESH_HPP
#define VLX_ENGINE_COMPONENTS_MISSING_MESH_HPP

#include "engine/assets/asset_id.hpp"

#include <string>

namespace vlx::engine::components
{
    struct MissingMesh
    {
        assets::AssetId asset;
        std::string mesh;
        std::string lastPath;
    };
} //namespace vlx::engine::components

#endif //VLX_ENGINE_COMPONENTS_MISSING_MESH_HPP
