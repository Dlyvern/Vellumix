#ifndef VLX_UI_UI_RENDERER_HPP
#define VLX_UI_UI_RENDERER_HPP

#include "draw_data.hpp"

#include "vellumix/gpu/command_list.hpp"
#include "vellumix/gpu/device.hpp"
#include "vellumix/gpu/format.hpp"
#include "vellumix/gpu/pipeline.hpp"
#include "vellumix/gpu/texture.hpp"
#include "vellumix/math/math.hpp"

#include <cstdint>
#include <memory>
#include <unordered_map>

namespace vlx::ui
{
    class UiRenderer
    {
    public:
        static std::unique_ptr<UiRenderer> create(gpu::Device& device, gpu::Format colorFormat);
        UiRenderer(const UiRenderer&) = delete;
        UiRenderer& operator=(const UiRenderer&) = delete;

        void render(gpu::CommandList& commands, const DrawData& drawData, math::Vec2 size);

    private:
        struct CachedTexture
        {
            std::unique_ptr<gpu::Texture> texture;
            uint64_t lastUsed{0};
        };

        enum class TextureKind : uint32_t
        {
            None,
            Font,
            Image,
            Missing,
            Inspected,
            InspectedNormal
        };

        struct SourceGpuData
        {
            uint32_t textureIndex{0};
            uint32_t textureKind{0};
        };

        UiRenderer(gpu::Device& device, gpu::GraphicsPipelineDesc pipeline);

        void removeUnusedTextures();
        SourceGpuData makeSourceData(const DrawSource& source);
        static uint32_t packLook(const TextureLook& look);

        const gpu::Texture* findTexture(const Font& font);
        const gpu::Texture* findTexture(const Bitmap& bitmap);
        const gpu::Texture* findTexture(uint64_t id, const gpu::TextureDesc& desc);

        gpu::Device& m_device;
        gpu::GraphicsPipelineDesc m_pipeline;
        std::unordered_map<uint64_t, CachedTexture> m_textures;
        uint64_t m_frame{0};
    };
} //namespace vlx::ui

#endif //VLX_UI_UI_RENDERER_HPP
