#ifndef VLX_EDITOR_LIGHT_PROBE_FILL_HPP
#define VLX_EDITOR_LIGHT_PROBE_FILL_HPP

#include "scene_document.hpp"

#include "engine/load_progress.hpp"
#include "engine/model_loader.hpp"
#include "engine/scene_renderer.hpp"

#include <optional>
#include <string>

namespace vlx::editor
{
    class LightProbeFill
    {
    public:
        LightProbeFill(const engine::ModelLoader& models, const SceneDocument& document);

        void setSceneRenderer(engine::SceneRenderer* sceneRenderer);

        std::string findObstacle() const;
        void start();
        void stop();
        bool takeEnded();

        bool isFilling() const;
        engine::ProbeFillStatus getStatus() const;
        std::string describe() const;
        std::optional<engine::LoadProgress> getProgress() const;

    private:
        const engine::ModelLoader& m_models;
        const SceneDocument& m_document;
        engine::SceneRenderer* m_sceneRenderer{nullptr};
        bool m_wasFilling{false};
    };
} //namespace vlx::editor

#endif //VLX_EDITOR_LIGHT_PROBE_FILL_HPP
