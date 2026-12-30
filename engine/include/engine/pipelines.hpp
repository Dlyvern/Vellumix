#ifndef VLX_ENGINE_PIPELINES_HPP
#define VLX_ENGINE_PIPELINES_HPP

#include "engine/asset_store.hpp"
#include "engine/events/events.hpp"
#include "engine/pipeline_progress.hpp"
#include "engine/scene_programs.hpp"
#include "engine/when_missing.hpp"

#include "vellumix/gpu/device.hpp"

#include <cstdint>
#include <functional>
#include <string>

namespace vlx::engine
{
    namespace assets
    {
        struct MaterialFile;
    }

    class Scene;
    class SceneRenderer;
    class Upscaler;

    struct ShaderNotReady
    {
        std::string material;
    };

    class Pipelines
    {
    public:
        Pipelines(gpu::Device& device, SceneRenderer& sceneRenderer, Upscaler& upscaler, std::function<void()> askForEffects);
        Pipelines(const Pipelines&) = delete;
        Pipelines& operator=(const Pipelines&) = delete;

        void setAutomatic(bool automatic);
        bool isAutomatic() const;

        void setWhenMissing(WhenMissing whenMissing);
        WhenMissing getWhenMissing() const;

        void setCoreLimit(uint32_t limit);
        uint32_t getCoreLimit() const;

        void prepareEffects();
        void prepareUnusedEffects();
        void prepare(Scene& scene);
        bool prepare(MeshId mesh);
        bool prepare(MaterialId material);
        bool prepare(const assets::MaterialFile& material, ProgramId program);

        bool isReady() const;
        const PipelineProgress& getProgress() const;

        void setReporting(bool reporting);
        bool isReporting() const;
        Events& events();

        void update(bool usesFsr);
        bool canShowPicture() const;
        bool canUpscale() const;

    private:
        void reportMissing();

        gpu::Device& m_device;
        SceneRenderer& m_sceneRenderer;
        Upscaler& m_upscaler;
        std::function<void()> m_askForEffects;
        PipelineProgress m_progress;
        Events m_events;
        bool m_isAutomatic{true};
        bool m_isReporting{true};
        bool m_preparesUnused{false};
        bool m_usesFsr{false};
        bool m_hasAskedForEffects{false};
        bool m_hasAskedForUnused{false};
        bool m_hasAskedForUpscaler{false};
        bool m_areEffectsReady{false};
        bool m_isUpscalerReady{false};
        bool m_canShowPicture{false};
    };
} //namespace vlx::engine

#endif //VLX_ENGINE_PIPELINES_HPP
