#include "vellumix/ui/ui_renderer.hpp"

#include "vellumix/ui/bitmap.hpp"
#include "vellumix/ui/font.hpp"

#include "vellumix/core/log.hpp"
#include "vellumix/gpu/shader_file.hpp"

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <utility>
#include <vector>

namespace vlx::ui
{
    namespace
    {
        constexpr uint64_t k_keepTextureFrames = 300;
        constexpr uint32_t k_verticesPerQuad = 6;
    } //namespace

    std::unique_ptr<UiRenderer> UiRenderer::create(gpu::Device& device, gpu::Format colorFormat)
    {
        gpu::GraphicsPipelineDesc pipeline;
        pipeline.vertexShader = gpu::loadShader("ui.vert");
        pipeline.fragmentShader = gpu::loadShader("ui.frag");

        if(pipeline.vertexShader.empty() || pipeline.fragmentShader.empty())
            return nullptr;

        pipeline.colorFormat = colorFormat;
        pipeline.blendMode = gpu::BlendMode::Alpha;
        pipeline.depthTest = false;
        pipeline.depthWrite = false;
        device.preparePipeline(pipeline, gpu::PipelinePriority::High);

        return std::unique_ptr<UiRenderer>(new UiRenderer(device, std::move(pipeline)));
    }

    UiRenderer::UiRenderer(gpu::Device& device, gpu::GraphicsPipelineDesc pipeline) : m_device(device), m_pipeline(std::move(pipeline))
    {

    }

    void UiRenderer::render(gpu::CommandList& commands, const DrawData& drawData, math::Vec2 size)
    {
        static_assert(sizeof(DrawQuad) == 72 && offsetof(DrawQuad, shape) == 40 && offsetof(DrawQuad, startColor) == 56 && offsetof(DrawQuad, source) == 68, "DrawQuad must match the Quad struct in ui.vert");
        static_assert(sizeof(SourceGpuData) == 8, "SourceGpuData must match the Source struct in ui.vert");

        if(drawData.quads.empty() || size.x <= 0.0f || size.y <= 0.0f)
            return;

        ++m_frame;
        removeUnusedTextures();

        const uint64_t quadsSize = drawData.quads.size() * sizeof(DrawQuad);
        const gpu::FrameMemory quads = commands.allocateFrameMemory(quadsSize);
        const gpu::FrameMemory sources = commands.allocateFrameMemory(drawData.sources.size() * sizeof(SourceGpuData));

        if(!quads.valid() || !sources.valid())
            return;

        std::memcpy(quads.data, drawData.quads.data(), quadsSize);

        auto* sourceData = static_cast<SourceGpuData*>(sources.data);

        for(size_t i = 0; i < drawData.sources.size(); ++i)
            sourceData[i] = makeSourceData(drawData.sources[i]);

        struct PushConstants
        {
            math::Vec2 scale;
            uint64_t quads;
            uint64_t sources;
        };

        const PushConstants push{math::Vec2(2.0f) / size, quads.deviceAddress, sources.deviceAddress};

        commands.bindPipeline(m_pipeline);
        commands.pushConstants(&push, sizeof(push));
        commands.draw(static_cast<uint32_t>(drawData.quads.size()) * k_verticesPerQuad);
    }

    UiRenderer::SourceGpuData UiRenderer::makeSourceData(const DrawSource& source)
    {
        const auto fromTexture = [](const gpu::Texture* texture, TextureKind kind)
        {
            return texture ? SourceGpuData{texture->getIndex(), static_cast<uint32_t>(kind)} : SourceGpuData{0, static_cast<uint32_t>(TextureKind::Missing)};
        };

        if(source.font)
            return fromTexture(findTexture(*source.font), TextureKind::Font);

        if(source.bitmap)
            return fromTexture(findTexture(*source.bitmap), TextureKind::Image);

        if(source.textureIndex != DrawSource::k_noTexture)
            return {source.textureIndex, source.look ? packLook(*source.look) : static_cast<uint32_t>(TextureKind::Image)};

        return {};
    }

    uint32_t UiRenderer::packLook(const TextureLook& look)
    {
        constexpr uint32_t k_levelShift = 8;
        constexpr uint32_t k_channelShift = 16;
        constexpr uint32_t k_samplerShift = 24;

        const TextureKind kind = look.isNormal ? TextureKind::InspectedNormal : TextureKind::Inspected;
        const uint32_t sampler = gpu::getSamplerIndex(look.copies > 1 ? look.tiling : gpu::TextureTiling::Off);
        return static_cast<uint32_t>(kind) | look.level << k_levelShift | static_cast<uint32_t>(look.channel) << k_channelShift | sampler << k_samplerShift;
    }

    const gpu::Texture* UiRenderer::findTexture(const Font& font)
    {
        gpu::TextureDesc desc;
        desc.format = gpu::Format::R8Unorm;
        desc.extent = {font.getAtlasWidth(), font.getAtlasHeight()};
        desc.usage = gpu::TextureUsage::Sampled;
        desc.data = font.getAtlasPixels().data();

        return findTexture(font.getTextureId(), desc);
    }

    const gpu::Texture* UiRenderer::findTexture(const Bitmap& bitmap)
    {
        gpu::TextureDesc desc;
        desc.format = gpu::Format::RGBA8Srgb;
        desc.extent = {bitmap.getWidth(), bitmap.getHeight()};
        desc.usage = gpu::TextureUsage::Sampled;
        desc.mipLevels = bitmap.getMipLevels();

        const bool isNew = !m_textures.contains(bitmap.getTextureId());
        const std::vector<uint8_t> pixels = isNew ? bitmap.makeMipmaps() : std::vector<uint8_t>();
        desc.data = pixels.data();

        return findTexture(bitmap.getTextureId(), desc);
    }

    const gpu::Texture* UiRenderer::findTexture(uint64_t id, const gpu::TextureDesc& desc)
    {
        const auto [entry, added] = m_textures.try_emplace(id);
        CachedTexture& cached = entry->second;

        if(added)
        {
            cached.texture = gpu::Texture::create(m_device, desc);

            if(!cached.texture)
                VLX_ERROR("Failed to create a {}x{} ui texture", desc.extent.width, desc.extent.height);
        }

        cached.lastUsed = m_frame;
        return cached.texture.get();
    }

    void UiRenderer::removeUnusedTextures()
    {
        std::erase_if(m_textures, [this](const auto& entry) { return m_frame - entry.second.lastUsed > k_keepTextureFrames; });
    }
} //namespace vlx::ui
