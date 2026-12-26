#include "engine/upload.hpp"

#include "vellumix/core/log.hpp"

#include <optional>

namespace vlx::engine
{
    std::unique_ptr<gpu::Texture> uploadTexture(gpu::Device& device, const assets::TextureData& data, bool srgb)
    {
        gpu::TextureDesc desc;
        desc.format = srgb ? gpu::toSrgb(data.format) : data.format;
        desc.extent = {data.width, data.height};
        desc.usage = gpu::TextureUsage::Sampled;
        desc.mipLevels = static_cast<uint32_t>(data.mipmaps.size());
        desc.data = data.bytes.data();

        return gpu::Texture::create(device, desc);
    }

    bool uploadMesh(const std::shared_ptr<GeometryBuffer>& geometry, const assets::MeshData& data, std::span<const MaterialId> materials, Mesh& out)
    {
        const std::optional<GeometryRange> range = geometry->add(data.vertices, data.indices);

        if(!range)
        {
            VLX_ERROR("Failed to upload mesh {}", data.name);
            return false;
        }

        out.name = data.name;
        out.geometry = geometry;
        out.firstVertex = range->firstVertex;
        out.sections.clear();
        out.sections.reserve(data.parts.size());

        if(!data.vertices.empty())
        {
            out.bounds.min = data.vertices.front().position;
            out.bounds.max = data.vertices.front().position;

            for(const assets::MeshVertex& vertex : data.vertices)
            {
                out.bounds.min = math::min(out.bounds.min, vertex.position);
                out.bounds.max = math::max(out.bounds.max, vertex.position);
            }
        }

        for(const assets::MeshPart& part : data.parts)
        {
            MeshSection& section = out.sections.emplace_back();
            section.firstIndex = range->firstIndex + part.indexOffset;
            section.indexCount = part.indexCount;

            if(part.materialIndex < materials.size())
                section.material = materials[part.materialIndex];

            section.levels.reserve(part.levels.size());

            for(const assets::MeshLevel& level : part.levels)
                section.levels.push_back({range->firstIndex + level.indexOffset, level.indexCount, level.error});
        }

        return true;
    }
} //namespace vlx::engine
