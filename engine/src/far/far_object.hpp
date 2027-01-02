#ifndef VLX_ENGINE_FAR_OBJECT_HPP
#define VLX_ENGINE_FAR_OBJECT_HPP

#include "engine/asset_store.hpp"
#include "engine/assets/asset_id.hpp"
#include "engine/assets/model_data.hpp"

#include "vellumix/math/math.hpp"

#include <functional>
#include <map>
#include <string>
#include <vector>

namespace vlx::engine
{
    struct FarObject
    {
        Primitive primitive{Primitive::None};
        assets::AssetId model;
        std::string mesh;
        std::map<std::string, assets::AssetId, std::less<>> ownMaterials;
        math::Mat4 matrix{1.0f};
    };

    struct FarMaterial
    {
        assets::AssetId model;
        std::string name;
        assets::AssetId file;

        bool operator==(const FarMaterial&) const = default;
    };

    struct FarVersion
    {
        static constexpr float k_error = 0.14f;

        assets::PackedMesh mesh;
        std::vector<FarMaterial> materials;

        bool isEmpty() const { return mesh.parts.empty(); }
    };
} //namespace vlx::engine

#endif //VLX_ENGINE_FAR_OBJECT_HPP
