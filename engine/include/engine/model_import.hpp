#ifndef VLX_ENGINE_MODEL_IMPORT_HPP
#define VLX_ENGINE_MODEL_IMPORT_HPP

#include "engine/assets/asset_meta.hpp"
#include "engine/assets/material_data.hpp"
#include "engine/assets/model_data.hpp"

#include "vellumix/math/aabb.hpp"

#include <cstdint>
#include <span>
#include <string>
#include <vector>

namespace vlx::engine
{
    struct ModelImport
    {
        struct MaterialGuess
        {
            std::string name;
            assets::AlphaMode alphaMode{assets::AlphaMode::Opaque};
            bool hasTexture{false};
            bool canCompress{false};
        };

        std::vector<MaterialGuess> materials;
        std::vector<std::string> meshes;
        std::vector<std::string> missingTextures;
        math::AABB bounds;
        uint64_t triangleCount{0};
        bool hasPackedSpecular{false};
        assets::ImportSettings settings;

        void setBounds(std::span<const assets::MeshInstance> instances, std::span<const math::AABB> meshBounds);
    };
} //namespace vlx::engine

#endif //VLX_ENGINE_MODEL_IMPORT_HPP
