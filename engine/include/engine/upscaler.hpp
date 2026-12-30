#ifndef VLX_ENGINE_UPSCALER_HPP
#define VLX_ENGINE_UPSCALER_HPP

#include "vellumix/gpu/command_list.hpp"
#include "vellumix/gpu/pipeline.hpp"
#include "vellumix/gpu/texture.hpp"
#include "vellumix/graph/render_graph_pass.hpp"
#include "vellumix/math/math.hpp"

#include <array>
#include <cstdint>
#include <initializer_list>
#include <memory>
#include <vector>

namespace vlx::gpu
{
    class Device;
    class Dlss;
}

namespace vlx::graph
{
    class RenderGraph;
}

namespace vlx::engine
{
    class Camera;
    class ScreenMotion;

    enum class Upscaling : uint32_t
    {
        Off = 0,
        Quality = 1,
        Balanced = 2,
        Performance = 3
    };

    enum class UpscalingMethod : uint32_t
    {
        Fsr = 0,
        Dlss = 1
    };

    class Upscaler
    {
    public:
        static std::unique_ptr<Upscaler> create(gpu::Device& device);
        ~Upscaler();
        Upscaler(const Upscaler&) = delete;
        Upscaler& operator=(const Upscaler&) = delete;

        void preparePipelines(gpu::Device& device) const;
        bool isReady(gpu::Device& device) const;

        void addPasses(graph::RenderGraph& graph, graph::TargetHandle color, const ScreenMotion& screenMotion, graph::TargetHandle viewport);

        void setCamera(const Camera* camera);
        void resetHistory();

        void setMode(Upscaling mode);
        Upscaling getMode() const;

        void setMethod(UpscalingMethod method);
        UpscalingMethod getMethod() const;

        void setSharpness(float sharpness);
        float getSharpness() const;

        void setPictureScale(float scale);
        float getPictureScale() const;

        gpu::Extent2D getPictureExtent(gpu::Extent2D viewport) const;
        gpu::Extent2D getRenderExtent(gpu::Extent2D viewport) const;
        graph::TargetHandle getResult() const;

        math::Vec2 getJitter() const;
        float getTextureBias() const;

    private:
        struct GpuData;

        enum class Step : uint32_t
        {
            PrepareInputs,
            FarthestDepth,
            ShadingChangePyramid,
            ShadingChange,
            PrepareReactivity,
            LumaInstability,
            Accumulate,
            Sharpen
        };

        static constexpr uint32_t k_stepCount = 8;
        static constexpr uint32_t k_changeLevels = 3;

        explicit Upscaler(gpu::Device& device);

        void render(gpu::CommandList& commands);
        void renderFsr(gpu::CommandList& commands, gpu::Extent2D size, gpu::Extent2D full);
        bool renderDlss(gpu::CommandList& commands, gpu::Extent2D size, gpu::Extent2D full);
        bool resizeTargets(gpu::Extent2D size, gpu::Extent2D full);
        void resizeDlssTargets(gpu::Extent2D full);
        bool hasAllTargets() const;
        void clear(gpu::CommandList& commands, graph::TargetHandle target, float value) const;
        uint64_t uploadData(gpu::CommandList& commands, float exposure) const;
        void dispatch(gpu::CommandList& commands, Step step, uint64_t data, gpu::Extent2D size, uint32_t groupSize, std::initializer_list<graph::TargetHandle> writes) const;
        static gpu::Extent2D divide(gpu::Extent2D extent, float ratio);
        float getRatio() const;
        uint32_t getJitterCount() const;

        gpu::Device& m_device;
        std::unique_ptr<gpu::Dlss> m_dlss;
        graph::RenderGraph* m_graph{nullptr};
        const Camera* m_camera{nullptr};
        std::array<gpu::ComputePipelineDesc, k_stepCount> m_pipelines;

        graph::TargetHandle m_color;
        const ScreenMotion* m_screenMotion{nullptr};
        graph::TargetHandle m_viewport;

        graph::TargetHandle m_dilatedMotion;
        graph::TargetHandle m_dilatedDepth;
        graph::TargetHandle m_reconstructedDepth;
        graph::TargetHandle m_intermediate;
        graph::TargetHandle m_reactiveMasks;
        graph::TargetHandle m_farthestDepth;
        graph::TargetHandle m_shadingChange;
        graph::TargetHandle m_newLocks;
        graph::TargetHandle m_output;
        std::array<graph::TargetHandle, k_changeLevels> m_changeLevels;
        std::array<graph::TargetHandle, 2> m_luma;
        std::array<graph::TargetHandle, 2> m_lumaHistory;
        std::array<graph::TargetHandle, 2> m_accumulation;
        std::array<graph::TargetHandle, 2> m_history;
        std::vector<graph::TargetHandle> m_targets;

        Upscaling m_mode{Upscaling::Off};
        UpscalingMethod m_method{UpscalingMethod::Fsr};
        float m_sharpness{0.0f};
        float m_pictureScale{1.0f};
        math::Vec2 m_previousJitter{0.0f};
        float m_previousExposure{0.0f};
        uint32_t m_current{0};
        uint32_t m_jitterFrame{0};
        uint32_t m_framesSinceReset{0};
    };
} //namespace vlx::engine

#endif //VLX_ENGINE_UPSCALER_HPP
