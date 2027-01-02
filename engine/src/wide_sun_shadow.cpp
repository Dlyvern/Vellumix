#include "wide_sun_shadow.hpp"

#include "sun_projection.hpp"

#include <algorithm>
#include <cmath>
#include <numeric>

namespace vlx::engine
{
    WideSunShadow::WideSunShadow(Coverage coverage) : m_coverage(coverage)
    {

    }

    void WideSunShadow::createTarget(graph::RenderGraph& graph)
    {
        const char* name = m_coverage == Coverage::AllAround ? "Wide sun shadows" : "Fog sun shadows";

        m_graph = &graph;
        m_target = graph.createTarget({name, graph::RenderGraph::k_depthFormat, {1, 1}});
    }

    graph::TargetHandle WideSunShadow::getTarget() const
    {
        return m_target;
    }

    bool WideSunShadow::isActive() const
    {
        return m_active;
    }

    bool WideSunShadow::isKept() const
    {
        return std::ranges::any_of(m_strips, [](const Strip& strip) { return strip.shadow.isDrawn(); });
    }

    void WideSunShadow::forget()
    {
        for(Strip& strip : m_strips)
            strip.shadow.forget();
    }

    void WideSunShadow::markChanged(std::span<const math::AABB> sceneChanges)
    {
        for(uint32_t i = 0; i < k_stripCount; ++i)
        {
            if(!m_strips[i].shadow.isDrawn())
                continue;

            const math::Frustum area = makeStripFrustum(i, 1);

            if(std::ranges::any_of(sceneChanges, [&](const math::AABB& bounds) { return math::intersects(area, bounds); }))
                m_strips[i].shadow.forget();
        }
    }

    void WideSunShadow::update(const Camera& camera, const RenderSun& sun, float radius, uint32_t windInterval)
    {
        ++m_frame;
        m_windInterval = windInterval;
        m_active = false;

        if(!m_graph)
            return;

        const bool needed = radius > 0.0f;
        const uint32_t size = needed ? k_resolution : 1;

        if(m_graph->getExtent(m_target).width != size)
            m_graph->resizeTarget(m_target, {size, size});

        m_active = needed && sun.castShadow && m_graph->getTexture(m_target).valid();

        const math::Vec3 center = camera.getPosition();
        const bool fits = m_radius == radius && m_sunDirection == sun.direction && math::length(center - m_center) <= radius * k_moveMargin;

        if(!m_active || !fits)
            forget();

        if(!m_active)
            return;

        if(!isKept())
        {
            const float mapRadius = radius * (1.0f + k_moveMargin);

            m_matrix = makeSunMatrix(center, mapRadius, sun.direction, k_resolution, 0.0f);
            m_center = center;
            m_sunDirection = sun.direction;
            m_radius = radius;
            m_texelSize = mapRadius * 2.0f / static_cast<float>(k_resolution);
        }

        if(m_coverage == Coverage::VisibleAir)
            updateVisibleAir(camera, windInterval > 1);
    }

    void WideSunShadow::updateVisibleAir(const Camera& camera, bool skipsFrames)
    {
        constexpr float k_airNear = 0.01f;
        constexpr float k_paddingTexels = 2.0f;
        constexpr float k_turnMargin = 1.15f;
        constexpr float k_walkMargin = 1.0f;

        Camera air = camera;
        air.setNear(k_airNear);
        air.setFar(m_radius);

        const math::Mat4 toWorld = math::inverse(air.getProjectionMatrix() * air.getViewMatrix());
        size_t corner = 0;

        m_airCorners[corner++] = camera.getPosition();

        for(const float x : {-1.0f, 1.0f})
        {
            for(const float y : {-1.0f, 1.0f})
            {
                const math::Vec4 world = toWorld * math::Vec4(x, y, 1.0f, 1.0f);
                m_airCorners[corner++] = math::Vec3(world) / world.w;
            }
        }

        float padding = k_paddingTexels * m_texelSize;

        if(skipsFrames)
        {
            padding += k_walkMargin;
            air.setFOV(math::degrees(2.0f * std::atan(std::tan(math::radians(air.getFOV()) * 0.5f) * k_turnMargin)));
        }

        m_airCasters = makeCasterFrustum(math::makeFrustum(air.getProjectionMatrix() * air.getViewMatrix()), m_sunDirection, padding);
    }

    bool WideSunShadow::coversVisibleAir(const Strip& strip) const
    {
        if(!strip.casters)
            return true;

        const float reach = m_texelSize;

        return std::ranges::all_of(strip.casters->planes, [&](const math::Plane& plane)
        {
            return std::ranges::all_of(m_airCorners, [&](const math::Vec3& corner) { return math::dot(plane.normal, corner) + plane.distance >= reach; });
        });
    }

    bool WideSunShadow::isOutdated(uint32_t index, const RenderScene& scene)
    {
        Strip& strip = m_strips[index];

        if(!strip.shadow.isDrawn() || !coversVisibleAir(strip))
            return true;

        const bool followsHoles = m_coverage == Coverage::VisibleAir;
        const bool followsWind = followsHoles || !scene.hasWind();
        const bool isItsTurn = index * m_windInterval / k_stripCount == m_frame % m_windInterval;

        if(!isItsTurn)
            return false;

        const math::Frustum area = makeStripFrustum(index, 1);
        return (followsWind && strip.shadow.hasOutdatedPlants(scene, area)) || (followsHoles && strip.shadow.hasOutdatedHoles(scene, area));
    }

    void WideSunShadow::findRuns(const RenderScene& scene)
    {
        m_runs.clear();

        if(!m_active)
            return;

        for(uint32_t i = 0; i < k_stripCount; ++i)
        {
            if(!isOutdated(i, scene))
                continue;

            const bool onlyVisibleAir = m_coverage == Coverage::VisibleAir && m_strips[i].shadow.mayMove();
            const bool continuesRun = !m_runs.empty() && m_runs.back().firstStrip + m_runs.back().stripCount == i && m_runs.back().onlyVisibleAir == onlyVisibleAir;

            if(!continuesRun)
                m_runs.push_back({.firstStrip = i, .onlyVisibleAir = onlyVisibleAir});

            ++m_runs.back().stripCount;
        }
    }

    void WideSunShadow::addViews(GpuDrawList& drawList, const DrawCounters& counters, const RenderScene& scene, DetailLevel detail)
    {
        findRuns(scene);

        const math::Vec4 eye(m_sunDirection, 0.0f);
        const DetailLimit limit{.viewer = getSunPosition(m_sunDirection), .error = m_texelSize};

        for(Run& run : m_runs)
        {
            const std::array<math::Frustum, 2> frustums{makeStripFrustum(run.firstStrip, run.stripCount), m_airCasters};
            const std::span<const math::Frustum> used(frustums.data(), run.onlyVisibleAir ? 2 : 1);

            run.view = drawList.addView(used, limit.at(detail), DrawFilter::SolidObjects, counters.getAddress(DrawGroup::WideSunShadows), eye);
        }
    }

    math::Frustum WideSunShadow::makeStripFrustum(uint32_t firstStrip, uint32_t stripCount) const
    {
        const float stripWidth = 2.0f / static_cast<float>(k_stripCount);
        const float width = static_cast<float>(stripCount) * stripWidth;
        const float middle = static_cast<float>(firstStrip) * stripWidth + width * 0.5f - 1.0f;

        const math::Mat4 crop = math::translate(math::scale(math::identity(), math::Vec3(2.0f / width, 1.0f, 1.0f)), math::Vec3(-middle, 0.0f, 0.0f));
        return makeSunFrustum(crop * m_matrix);
    }

    void WideSunShadow::render(gpu::CommandList& commands, const RenderScene& scene, const GpuDrawList& drawList, const ProgramPipelines& pipelines)
    {
        if(m_runs.empty())
            return;

        const uint32_t outdatedStrips = std::accumulate(m_runs.begin(), m_runs.end(), 0u, [](uint32_t sum, const Run& run) { return sum + run.stripCount; });
        const bool drawsAll = outdatedStrips == k_stripCount;

        gpu::DepthAttachment map;
        map.texture = m_graph->getTexture(m_target);
        map.store = true;
        map.keep = !drawsAll;

        if(!commands.beginRendering(std::span<const gpu::ColorAttachment>{}, map))
            return;

        for(const Run& run : m_runs)
        {
            gpu::Rect2D rect;
            rect.x = static_cast<int32_t>(run.firstStrip * k_stripWidth);
            rect.width = run.stripCount * k_stripWidth;
            rect.height = k_resolution;

            commands.setScissor(rect);

            if(!drawsAll)
                commands.clearDepth(rect);

            const bool succeeded = drawList.record(commands, scene, run.view, m_matrix, pipelines);

            for(Strip& strip : std::span(m_strips).subspan(run.firstStrip, run.stripCount))
            {
                strip.casters = run.onlyVisibleAir ? std::optional(m_airCasters) : std::nullopt;
                strip.shadow.finishDrawing(succeeded, scene);
            }
        }

        commands.endRendering();
    }

    uint32_t WideSunShadow::getTextureIndex() const
    {
        return m_graph->getTextureIndex(m_target);
    }

    const math::Mat4& WideSunShadow::getMatrix() const
    {
        return m_matrix;
    }

    float WideSunShadow::getRadius() const
    {
        return m_radius;
    }

    float WideSunShadow::getTexelSize() const
    {
        return m_texelSize;
    }
} //namespace vlx::engine
