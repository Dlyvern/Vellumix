#ifndef VLX_ENGINE_TRANSLUCENT_RENDERER_HPP
#define VLX_ENGINE_TRANSLUCENT_RENDERER_HPP

#include "detail_limit.hpp"
#include "draw_list.hpp"
#include "look_pipelines.hpp"
#include "mesh_gpu_data.hpp"
#include "program_pipelines.hpp"
#include "render_scene.hpp"
#include "translucent_draw.hpp"

#include "vellumix/gpu/command_list.hpp"
#include "vellumix/gpu/format.hpp"
#include "vellumix/gpu/types.hpp"
#include "vellumix/math/aabb.hpp"
#include "vellumix/math/frustum.hpp"
#include "vellumix/math/math.hpp"

#include <cstddef>
#include <cstdint>
#include <memory>
#include <vector>

namespace vlx::engine
{
    class BackgroundPicture;
    class ScreenMotion;

    class TranslucentRenderer
    {
    public:
        struct View
        {
            const RenderScene* scene{nullptr};
            math::Mat4 viewProjection{1.0f};
            uint64_t sceneData{0};
            gpu::TextureHandle color;
            gpu::TextureHandle depth;
            uint32_t scatterTexture{k_noTexture};
            BackgroundPicture* background{nullptr};
        };

        static std::unique_ptr<TranslucentRenderer> create(gpu::Format colorFormat, gpu::Format depthFormat);
        void addPipelines(LookPipelines& looks) const;

        void clear();
        void choose(const RenderScene& scene, const ScenePrograms& programs, const math::Frustum& frustum, const DetailLimit& detail, float metresPerPixel);
        bool isEmpty() const;
        bool scatters() const;
        bool bends() const;
        uint64_t countTriangles() const;

        void draw(gpu::CommandList& commands, const View& view) const;
        void drawBehindScatter(gpu::CommandList& commands, const View& view) const;
        void drawSolid(gpu::CommandList& commands, const View& view) const;
        void drawMotion(gpu::CommandList& commands, const View& view, const ScreenMotion& motion) const;
        void drawScatter(gpu::CommandList& commands, const RenderScene& scene, const math::Mat4& viewProjection, uint64_t sceneData) const;

    private:
        enum Part : uint32_t
        {
            BehindScatter = 1 << 24,
            FartherWalls = 1 << 25,
            NearestWall = 1 << 26
        };

        struct PushConstants
        {
            MeshPushConstants mesh;
            uint32_t drawOrderAndPart{0};
            uint32_t scatterTexture{k_noTexture};
            uint32_t pictureTexture{k_noTexture};
            uint32_t surfaceTexture{k_noTexture};
            uint32_t nearestTexture{k_noTexture};
            float closenessScale{0.0f};
        };

        TranslucentRenderer() = default;

        static bool begin(gpu::CommandList& commands, const View& view);
        bool drawNearestFaces(gpu::CommandList& commands, const View& view, const TranslucentDraw& draw, PushConstants& push, const gpu::Rect2D& rect) const;
        static gpu::Rect2D findRect(const math::AABB& bounds, const math::Mat4& viewProjection, gpu::Extent2D extent);

        void drawLayers(gpu::CommandList& commands, const View& view, size_t drawCount, uint32_t part) const;
        bool drawWalls(gpu::CommandList& commands, const View& view, const TranslucentDraw& draw, PushConstants push, const gpu::Rect2D& rect) const;
        void record(gpu::CommandList& commands, const MeshPipelines& pipelines, PushConstants push, const TranslucentDraw& draw, const TranslucentDraw* previous) const;

        MeshPipelines m_depth;
        ProgramPipelines m_seeThrough;
        ProgramPipelines m_solid;
        ProgramPipelines m_scatter;
        ProgramPipelines m_motion;
        std::vector<TranslucentDraw> m_draws;
    };
} //namespace vlx::engine

#endif //VLX_ENGINE_TRANSLUCENT_RENDERER_HPP
