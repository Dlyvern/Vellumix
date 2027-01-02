#ifndef VLX_ENGINE_MATERIAL_PREVIEW_RENDERER_HPP
#define VLX_ENGINE_MATERIAL_PREVIEW_RENDERER_HPP

#include "engine/asset_store.hpp"
#include "engine/material_preview.hpp"

#include "vellumix/gpu/command_list.hpp"
#include "vellumix/gpu/device.hpp"
#include "vellumix/gpu/pipeline.hpp"
#include "vellumix/gpu/texture.hpp"
#include "vellumix/math/math.hpp"

#include <cstdint>
#include <memory>
#include <optional>

namespace vlx::engine
{
    struct MeshPipelines;
    struct MeshPushConstants;

    class MaterialPreviewRenderer
    {
    public:
        static std::unique_ptr<MaterialPreviewRenderer> create(gpu::Device& device);
        ~MaterialPreviewRenderer();
        MaterialPreviewRenderer(const MaterialPreviewRenderer&) = delete;
        MaterialPreviewRenderer& operator=(const MaterialPreviewRenderer&) = delete;

        void render(gpu::CommandList& commands, MaterialPreview& preview);

    private:
        struct View
        {
            math::Mat4 viewProjection{1.0f};
            math::Vec3 position{0.0f};
            math::Vec3 forward{0.0f};
            math::Vec3 right{0.0f};
            math::Vec3 up{0.0f};
        };

        struct BallPush;

        explicit MaterialPreviewRenderer(gpu::Device& device);

        bool loadPipelines();
        void preparePipelines();
        bool prepareBallPipeline(const Material& material, const MaterialProgram* program);
        bool loadBall();
        bool createTargets();
        bool resize(gpu::Extent2D pictureSize);

        static View makeView(gpu::Extent2D size, bool ballOnly);
        uint64_t writeScene(gpu::CommandList& commands, const View& view, const PreviewLight& light, const math::Mat4& lightMatrix, uint64_t boxValues, float materialTime) const;

        bool drawSurroundings(gpu::CommandList& commands, const PreviewLight& light);
        gpu::GraphicsPipelineDesc makeBallPipeline(const Material& material, const MaterialProgram* program) const;
        gpu::GraphicsPipelineDesc makeShadowPipeline(const Material& material, const MaterialProgram* program) const;
        bool drawShadow(gpu::CommandList& commands, const Material& material, const gpu::GraphicsPipelineDesc& pipeline, const BallPush& push) const;
        bool drawFarWall(gpu::CommandList& commands, const gpu::GraphicsPipelineDesc& pipeline, const BallPush& push);
        bool drawScene(gpu::CommandList& commands, const View& view, const PreviewLook& look, const Material& material, const gpu::GraphicsPipelineDesc& pipeline, const BallPush& push) const;
        bool drawPicture(gpu::CommandList& commands, const gpu::Texture& picture, TonemapCurve curve) const;

        void drawBall(gpu::CommandList& commands, const gpu::GraphicsPipelineDesc& pipeline, gpu::CullMode cullMode, const BallPush& push) const;
        static void drawFullscreen(gpu::CommandList& commands, const gpu::GraphicsPipelineDesc& pipeline, const void* push, uint32_t pushSize);

        gpu::Device& m_device;

        std::unique_ptr<MeshPipelines> m_meshPipelines;
        std::unique_ptr<MeshPipelines> m_shadowPipelines;
        gpu::GraphicsPipelineDesc m_translucentPipeline;
        gpu::GraphicsPipelineDesc m_decalPipeline;
        gpu::GraphicsPipelineDesc m_floorPipeline;
        gpu::GraphicsPipelineDesc m_surroundingsPipeline;
        gpu::GraphicsPipelineDesc m_picturePipeline;

        Mesh m_ball;
        std::unique_ptr<gpu::Texture> m_shadowMap;
        std::unique_ptr<gpu::Texture> m_surroundings;
        std::optional<PreviewLight> m_surroundingsLight;
        std::unique_ptr<gpu::Texture> m_color;
        std::unique_ptr<gpu::Texture> m_farWall;
        std::unique_ptr<gpu::Texture> m_depth;
        gpu::Extent2D m_pictureSize;
    };
} //namespace vlx::engine

#endif //VLX_ENGINE_MATERIAL_PREVIEW_RENDERER_HPP
