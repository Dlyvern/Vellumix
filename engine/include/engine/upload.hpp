#ifndef VLX_ENGINE_UPLOAD_HPP
#define VLX_ENGINE_UPLOAD_HPP

#include "engine/asset_store.hpp"
#include "engine/assets/model_data.hpp"
#include "engine/assets/texture_data.hpp"
#include "engine/geometry_buffer.hpp"

#include "vellumix/gpu/device.hpp"
#include "vellumix/gpu/texture.hpp"

#include <memory>
#include <span>

namespace vlx::engine
{
    gpu::TextureDesc describeTexture(const assets::TextureData& data, bool srgb);
    std::unique_ptr<gpu::Texture> uploadTexture(gpu::Device& device, const assets::TextureData& data, bool srgb, std::unique_ptr<gpu::TextureMemory> memory = nullptr);

    Mesh makeMesh(const std::shared_ptr<GeometryBuffer>& geometry, GeometryRange range, const assets::PackedMesh& data, std::span<const MaterialId> materials);
    bool uploadMesh(const std::shared_ptr<GeometryBuffer>& geometry, GeometryRange range, const assets::PackedMesh& data, std::span<const MaterialId> materials, Mesh& out);
} //namespace vlx::engine

#endif //VLX_ENGINE_UPLOAD_HPP
