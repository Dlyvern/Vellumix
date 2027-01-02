#include "translucent_renderer.hpp"

#include "background_blur.hpp"
#include "background_picture.hpp"
#include "screen_motion.hpp"

#include "vellumix/gpu/pipeline.hpp"
#include "vellumix/gpu/shader_file.hpp"

#include <algorithm>
#include <iterator>
#include <optional>

namespace vlx::engine
{
    std::unique_ptr<TranslucentRenderer> TranslucentRenderer::create(gpu::Format colorFormat, gpu::Format depthFormat)
    {
        auto renderer = std::unique_ptr<TranslucentRenderer>(new TranslucentRenderer());

        gpu::GraphicsPipelineDesc depth = makeMeshPipeline();
        depth.depthFormat = depthFormat;

        gpu::GraphicsPipelineDesc solid = depth;
        solid.fragmentShader = gpu::loadShader("static_mesh.frag");
        solid.colorFormat = colorFormat;
        solid.depthWrite = false;

        gpu::GraphicsPipelineDesc seeThrough = solid;
        seeThrough.fragmentShader = gpu::loadShader("static_mesh_translucent.frag");
        seeThrough.blendMode = gpu::BlendMode::Tinted;

        gpu::GraphicsPipelineDesc scatter = solid;
        scatter.fragmentShader = gpu::loadShader("background_scatter.frag");
        scatter.colorFormat = BackgroundBlur::k_scatterFormat;
        scatter.blendMode = gpu::BlendMode::AdditiveHighestAlpha;

        gpu::GraphicsPipelineDesc motion = solid;
        motion.vertexShader = gpu::loadShader("translucent_motion.vert");
        motion.fragmentShader = gpu::loadShader("translucent_motion.frag");
        motion.colorFormat = ScreenMotion::k_motionFormat;
        motion.extraColorFormats = {ScreenMotion::k_depthFormat, ScreenMotion::k_doubtFormat};
        motion.blendMode = gpu::BlendMode::Premultiplied;

        if(solid.vertexShader.empty() || solid.fragmentShader.empty() || seeThrough.fragmentShader.empty() || scatter.fragmentShader.empty() || motion.vertexShader.empty() || motion.fragmentShader.empty())
            return nullptr;

        const auto makePipelines = [](const gpu::GraphicsPipelineDesc& pipeline)
        {
            MeshPipelines pipelines;
            pipelines.opaque = pipeline;
            pipelines.addSwaying();
            return pipelines;
        };

        renderer->m_depth = makePipelines(depth);
        renderer->m_solid = {makePipelines(solid), &SceneProgram::translucentAsSolid};
        renderer->m_seeThrough = {makePipelines(seeThrough), &SceneProgram::translucent};
        renderer->m_scatter = {makePipelines(scatter), &SceneProgram::backgroundScatter};
        renderer->m_motion = {makePipelines(motion), &SceneProgram::translucentMotion};
        return renderer;
    }

    void TranslucentRenderer::addPipelines(LookPipelines& looks) const
    {
        looks.addTranslucent(m_depth);

        for(const ProgramPipelines* pipelines : {&m_solid, &m_seeThrough, &m_scatter, &m_motion})
            looks.addTranslucent(*pipelines);
    }

    void TranslucentRenderer::clear()
    {
        m_draws.clear();
    }

    void TranslucentRenderer::choose(const RenderScene& scene, const ScenePrograms& programs, const math::Frustum& frustum, const DetailLimit& detail, float metresPerPixel)
    {
        constexpr float k_fewestPixels = 0.25f;

        scene.findTranslucent(frustum, detail, m_draws);

        for(ProgramPipelines* pipelines : {&m_seeThrough, &m_solid, &m_scatter, &m_motion})
            pipelines->update(m_draws, programs);

        for(TranslucentDraw& draw : m_draws)
            draw.bends = draw.bends && metresPerPixel > 0.0f && draw.thickness > draw.distance * metresPerPixel * k_fewestPixels;

        for(size_t i = 1; i < m_draws.size(); ++i)
            m_draws[i].order = m_draws[i - 1].order + (m_draws[i].object != m_draws[i - 1].object ? 1 : 0);
    }

    bool TranslucentRenderer::isEmpty() const
    {
        return m_draws.empty();
    }

    bool TranslucentRenderer::scatters() const
    {
        return std::ranges::any_of(m_draws, &TranslucentDraw::scatters);
    }

    bool TranslucentRenderer::bends() const
    {
        return std::ranges::any_of(m_draws, &TranslucentDraw::bends);
    }

    uint64_t TranslucentRenderer::countTriangles() const
    {
        uint64_t triangles = 0;

        for(const TranslucentDraw& draw : m_draws)
            triangles += draw.indexCount / 3;

        return triangles;
    }

    void TranslucentRenderer::draw(gpu::CommandList& commands, const View& view) const
    {
        drawLayers(commands, view, m_draws.size(), 0);
    }

    void TranslucentRenderer::drawBehindScatter(gpu::CommandList& commands, const View& view) const
    {
        const auto nearestScatter = std::find_if(m_draws.rbegin(), m_draws.rend(), [](const TranslucentDraw& draw) { return draw.scatters; });

        if(nearestScatter == m_draws.rend())
            return;

        const auto firstInFront = std::ranges::upper_bound(m_draws, nearestScatter->order, {}, &TranslucentDraw::order);
        drawLayers(commands, view, static_cast<size_t>(std::distance(m_draws.begin(), firstInFront)), Part::BehindScatter);
    }

    void TranslucentRenderer::drawSolid(gpu::CommandList& commands, const View& view) const
    {
        if(!begin(commands, view))
            return;

        const PushConstants push{.mesh = view.scene->makePushConstants(view.viewProjection, view.sceneData)};
        const TranslucentDraw* previous = nullptr;

        for(const TranslucentDraw& draw : m_draws)
        {
            record(commands, m_solid.get(draw.program), push, draw, previous);
            previous = &draw;
        }

        commands.endRendering();
    }

    void TranslucentRenderer::drawMotion(gpu::CommandList& commands, const View& view, const ScreenMotion& motion) const
    {
        const PushConstants push{.mesh = view.scene->makePushConstants(view.viewProjection, view.sceneData), .pictureTexture = motion.getSolidMotionIndex()};
        const TranslucentDraw* previous = nullptr;
        bool isRendering = false;

        for(const TranslucentDraw& draw : m_draws)
        {
            PushConstants drawPush = push;

            if(view.background && draw.bends)
            {
                const gpu::Rect2D rect = findRect(draw.bounds, view.viewProjection, view.background->getExtent());

                if(rect.width == 0 || rect.height == 0)
                    continue;

                if(isRendering)
                    commands.endRendering();

                isRendering = false;

                if(!drawNearestFaces(commands, view, draw, drawPush, rect))
                    return;

                drawPush.drawOrderAndPart = Part::NearestWall;
                drawPush.surfaceTexture = view.background->getSurfacesIndex();
            }

            if(!isRendering)
            {
                if(!commands.beginRendering(motion.getAttachments(), {view.depth, true, true}))
                    return;

                isRendering = true;
                previous = nullptr;
            }

            record(commands, m_motion.get(draw.program), drawPush, draw, previous);
            previous = &draw;
        }

        if(isRendering)
            commands.endRendering();
    }

    void TranslucentRenderer::drawScatter(gpu::CommandList& commands, const RenderScene& scene, const math::Mat4& viewProjection, uint64_t sceneData) const
    {
        const PushConstants push{.mesh = scene.makePushConstants(viewProjection, sceneData)};
        const TranslucentDraw* previous = nullptr;

        for(const TranslucentDraw& draw : m_draws)
        {
            if(!draw.scatters)
                continue;

            record(commands, m_scatter.get(draw.program), push, draw, previous);
            previous = &draw;
        }
    }

    bool TranslucentRenderer::begin(gpu::CommandList& commands, const View& view)
    {
        return commands.beginRendering(view.color, std::nullopt, {view.depth, true, true});
    }

    gpu::Rect2D TranslucentRenderer::findRect(const math::AABB& bounds, const math::Mat4& viewProjection, gpu::Extent2D extent)
    {
        constexpr float k_nearest = 1e-3f;
        const math::Vec3 size(extent.width, extent.height, 1.0f);
        math::Vec3 least = size;
        math::Vec3 most(0.0f);

        for(int corner = 0; corner < 8; ++corner)
        {
            const math::Vec3 position(corner & 1 ? bounds.max.x : bounds.min.x, corner & 2 ? bounds.max.y : bounds.min.y, corner & 4 ? bounds.max.z : bounds.min.z);
            const math::Vec4 clip = viewProjection * math::Vec4(position, 1.0f);

            if(clip.w < k_nearest)
                return {0, 0, extent.width, extent.height};

            const math::Vec3 pixel = (math::Vec3(clip) / clip.w * 0.5f + 0.5f) * size;
            least = math::min(least, pixel - 1.0f);
            most = math::max(most, pixel + 2.0f);
        }

        const auto left = static_cast<int32_t>(std::max(least.x, 0.0f));
        const auto top = static_cast<int32_t>(std::max(least.y, 0.0f));
        const auto right = static_cast<int32_t>(std::min(most.x, size.x));
        const auto bottom = static_cast<int32_t>(std::min(most.y, size.y));
        return {left, top, static_cast<uint32_t>(std::max(right - left, 0)), static_cast<uint32_t>(std::max(bottom - top, 0))};
    }

    void TranslucentRenderer::drawLayers(gpu::CommandList& commands, const View& view, size_t drawCount, uint32_t part) const
    {
        PushConstants push{.mesh = view.scene->makePushConstants(view.viewProjection, view.sceneData), .drawOrderAndPart = part, .scatterTexture = view.scatterTexture};
        const TranslucentDraw* previous = nullptr;
        bool isRendering = false;

        for(size_t i = 0; i < drawCount; ++i)
        {
            const TranslucentDraw& draw = m_draws[i];
            gpu::Rect2D rect;

            if(view.background)
            {
                rect = findRect(draw.bounds, view.viewProjection, view.background->getExtent());

                if(rect.width == 0 || rect.height == 0)
                    continue;
            }

            if(view.background && draw.bends)
            {
                if(isRendering)
                    commands.endRendering();

                isRendering = false;

                if(!drawWalls(commands, view, draw, push, rect))
                    return;

                continue;
            }

            if(!isRendering)
            {
                if(!begin(commands, view))
                    return;

                isRendering = true;
                previous = nullptr;
            }

            record(commands, m_seeThrough.get(draw.program), push, draw, previous);
            previous = &draw;

            if(view.background)
                view.background->markChanged(rect);
        }

        if(isRendering)
            commands.endRendering();
    }

    bool TranslucentRenderer::drawNearestFaces(gpu::CommandList& commands, const View& view, const TranslucentDraw& draw, PushConstants& push, const gpu::Rect2D& rect) const
    {
        const BackgroundPicture& background = *view.background;

        if(!background.beginNearestFaces(commands, rect))
            return false;

        record(commands, m_depth, push, draw, nullptr);
        background.endNearestFaces(commands);

        push.nearestTexture = background.getNearestFacesIndex();
        push.closenessScale = background.getClosenessScale();
        return true;
    }

    bool TranslucentRenderer::drawWalls(gpu::CommandList& commands, const View& view, const TranslucentDraw& draw, PushConstants push, const gpu::Rect2D& rect) const
    {
        BackgroundPicture& background = *view.background;

        if(!drawNearestFaces(commands, view, draw, push, rect) || !begin(commands, view))
            return false;

        const MeshPipelines& seeThrough = m_seeThrough.get(draw.program);
        const uint32_t part = push.drawOrderAndPart;
        push.drawOrderAndPart = part | Part::FartherWalls;

        record(commands, seeThrough, push, draw, nullptr);
        commands.endRendering();
        background.markChanged(rect);

        if(!background.update(commands) || !begin(commands, view))
            return false;

        push.drawOrderAndPart = part | Part::NearestWall;
        push.pictureTexture = background.getPictureIndex();
        push.surfaceTexture = background.getSurfacesIndex();

        record(commands, seeThrough, push, draw, nullptr);
        commands.endRendering();
        background.markChanged(rect);

        if(!background.beginSurfaces(commands, rect))
            return false;

        record(commands, m_depth, push, draw, nullptr);
        background.endSurfaces(commands);
        return true;
    }

    void TranslucentRenderer::record(gpu::CommandList& commands, const MeshPipelines& pipelines, PushConstants push, const TranslucentDraw& draw, const TranslucentDraw* previous) const
    {
        static_assert(offsetof(PushConstants, drawOrderAndPart) == 104 && offsetof(PushConstants, closenessScale) == 124 && sizeof(PushConstants) == 128, "PushConstants must match the push block in static_mesh.glsl");

        if(!previous || previous->sways != draw.sways || previous->program != draw.program)
            commands.bindPipeline(pipelines.get(false, false, draw.sways, false));

        push.drawOrderAndPart |= draw.order;
        commands.pushConstants(&push, sizeof(push));

        if(!previous || previous->mirrored != draw.mirrored)
            commands.setFrontFace(draw.mirrored ? gpu::FrontFace::Clockwise : gpu::FrontFace::CounterClockwise);

        if(!previous || previous->geometry != draw.geometry || previous->indexType != draw.indexType)
            draw.geometry->bind(commands, draw.indexType);

        const auto drawSide = [&](gpu::CullMode hiddenSide)
        {
            commands.setCullMode(hiddenSide);
            commands.drawIndexed(draw.indexCount, draw.firstIndex, static_cast<int32_t>(draw.firstVertex), 1, draw.instance);
        };

        if(draw.doubleSided)
            drawSide(gpu::CullMode::Front);

        drawSide(gpu::CullMode::Back);
    }
} //namespace vlx::engine
