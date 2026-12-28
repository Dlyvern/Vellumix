#include "engine/upload.hpp"

#include "vellumix/core/log.hpp"

#include <utility>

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

    bool uploadMesh(const std::shared_ptr<GeometryBuffer>& geometry, GeometryRange range, const assets::PackedMesh& data, std::span<const MaterialId> materials, Mesh& out)
    {
        if(!geometry->write(range, data))
        {
            VLX_ERROR("Failed to upload mesh {}", data.name);
            return false;
        }

        const uint32_t firstIndex = range.getFirstIndexWord() * data.getIndicesPerWord();
        const uint32_t firstGroup = range.getFirstGroup();

        out.name = data.name;
        out.geometry = geometry;
        out.grid = data.grid;
        out.bounds = data.bounds;
        out.indexType = data.hasShortIndices ? gpu::IndexType::Uint16 : gpu::IndexType::Uint32;
        out.firstVertex = range.getFirstVertex();
        out.range = std::move(range);
        out.sections.clear();
        out.sections.reserve(data.parts.size());

        for(const assets::MeshPart& part : data.parts)
        {
            MeshSection& section = out.sections.emplace_back();
            section.firstIndex = firstIndex + part.indexOffset;
            section.indexCount = part.indexCount;
            section.groups = {firstGroup + part.groups.first, part.groups.count};

            if(part.materialIndex < materials.size())
                section.material = materials[part.materialIndex];

            section.levels.reserve(part.levels.size());

            for(const assets::MeshLevel& level : part.levels)
                section.levels.push_back({firstIndex + level.indexOffset, level.indexCount, level.error, {firstGroup + level.groups.first, level.groups.count}});
        }

        return true;
    }
} //namespace vlx::engine
