#include "engine/upload.hpp"

#include "vellumix/core/log.hpp"
#include "vellumix/gpu/buffer.hpp"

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

    bool uploadMesh(gpu::Device& device, const assets::MeshData& data, std::span<const MaterialId> materials, Mesh& out)
    {
        gpu::BufferDesc vertexDesc;
        vertexDesc.usage = gpu::BufferUsage::Vertex;
        vertexDesc.data = data.vertices.data();
        vertexDesc.size = data.vertices.size() * sizeof(assets::MeshVertex);

        gpu::BufferDesc indexDesc;
        indexDesc.usage = gpu::BufferUsage::Index;
        indexDesc.data = data.indices.data();
        indexDesc.size = data.indices.size() * sizeof(uint32_t);

        auto vertexBuffer = gpu::Buffer::create(device, vertexDesc);
        auto indexBuffer = gpu::Buffer::create(device, indexDesc);

        if(!vertexBuffer || !indexBuffer)
        {
            VLX_ERROR("Failed to upload mesh {}", data.name);
            return false;
        }

        out.name = data.name;
        out.vertexBuffer = std::move(vertexBuffer);
        out.indexBuffer = std::move(indexBuffer);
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
            section.firstIndex = part.indexOffset;
            section.indexCount = part.indexCount;

            if(part.materialIndex < materials.size())
                section.material = materials[part.materialIndex];
        }

        return true;
    }
} //namespace vlx::engine
