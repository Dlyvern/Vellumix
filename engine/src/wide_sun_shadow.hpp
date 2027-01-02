#ifndef VLX_ENGINE_WIDE_SUN_SHADOW_HPP
#define VLX_ENGINE_WIDE_SUN_SHADOW_HPP

#include "draw_counters.hpp"
#include "draw_list.hpp"
#include "gpu_draw_list.hpp"
#include "kept_shadow.hpp"
#include "program_pipelines.hpp"
#include "render_scene.hpp"

#include "engine/camera.hpp"
#include "engine/detail_level.hpp"

#include "vellumix/gpu/command_list.hpp"
#include "vellumix/graph/render_graph.hpp"
#include "vellumix/math/aabb.hpp"
#include "vellumix/math/frustum.hpp"
#include "vellumix/math/math.hpp"

#include <array>
#include <cstdint>
#include <optional>
#include <span>
#include <vector>

namespace vlx::engine
{
    class WideSunShadow
    {
    public:
        enum class Coverage
        {
            AllAround,
            VisibleAir
        };

        explicit WideSunShadow(Coverage coverage);

        void createTarget(graph::RenderGraph& graph);
        graph::TargetHandle getTarget() const;

        bool isActive() const;
        bool isKept() const;
        void forget();
        void markChanged(std::span<const math::AABB> sceneChanges);

        void update(const Camera& camera, const RenderSun& sun, float radius, uint32_t windInterval);
        void addViews(GpuDrawList& drawList, const DrawCounters& counters, const RenderScene& scene, DetailLevel detail);
        void render(gpu::CommandList& commands, const RenderScene& scene, const GpuDrawList& drawList, const ProgramPipelines& pipelines);

        uint32_t getTextureIndex() const;
        const math::Mat4& getMatrix() const;
        float getRadius() const;
        float getTexelSize() const;

    private:
        static constexpr uint32_t k_resolution = 2304;
        static constexpr uint32_t k_stripCount = 4;
        static constexpr uint32_t k_stripWidth = k_resolution / k_stripCount;
        static constexpr float k_moveMargin = 0.125f;

        static_assert(k_resolution % k_stripCount == 0, "Every strip must have the same width");

        struct Strip
        {
            KeptShadow shadow;
            std::optional<math::Frustum> casters;
        };

        struct Run
        {
            uint32_t firstStrip{0};
            uint32_t stripCount{0};
            bool onlyVisibleAir{false};
            uint32_t view{0};
        };

        void updateVisibleAir(const Camera& camera, bool skipsFrames);
        bool coversVisibleAir(const Strip& strip) const;
        bool isOutdated(uint32_t index, const RenderScene& scene);
        void findRuns(const RenderScene& scene);
        math::Frustum makeStripFrustum(uint32_t firstStrip, uint32_t stripCount) const;

        Coverage m_coverage;
        graph::RenderGraph* m_graph{nullptr};
        graph::TargetHandle m_target;

        bool m_active{false};
        math::Mat4 m_matrix{1.0f};
        math::Vec3 m_center{0.0f};
        math::Vec3 m_sunDirection{0.0f};
        float m_radius{0.0f};
        float m_texelSize{0.0f};

        uint64_t m_frame{0};
        uint32_t m_windInterval{1};
        math::Frustum m_airCasters;
        std::array<math::Vec3, 5> m_airCorners{};

        std::array<Strip, k_stripCount> m_strips{};
        std::vector<Run> m_runs;
    };
} //namespace vlx::engine

#endif //VLX_ENGINE_WIDE_SUN_SHADOW_HPP
