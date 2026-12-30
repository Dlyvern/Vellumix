#include "light_probe_fill.hpp"

#include "format_bytes.hpp"

#include <algorithm>
#include <format>
#include <utility>

namespace vlx::editor
{
    LightProbeFill::LightProbeFill(const engine::ModelLoader& models, const SceneDocument& document) : m_models(models), m_document(document)
    {

    }

    void LightProbeFill::setSceneRenderer(engine::SceneRenderer* sceneRenderer)
    {
        m_sceneRenderer = sceneRenderer;
    }

    std::string LightProbeFill::findObstacle() const
    {
        if(!m_sceneRenderer)
            return "The scene is not drawn";

        if(m_document.isLocked())
            return "Stop playing first";

        if(!m_document.getCells().isComplete())
            return "Load all cells in the World Map first";

        if(m_models.isLoading())
            return "Wait until all models are loaded";

        if(!m_sceneRenderer->getProbeSettings().enabled)
            return "Light probes are off in the settings";

        if(m_sceneRenderer->getProbeSettings().cacheMegabytes == 0)
            return "Memory for visited places is 0 MB";

        if(!m_sceneRenderer->canFillProbes())
            return "The light probes are not ready yet";

        return "";
    }

    void LightProbeFill::start()
    {
        if(!findObstacle().empty())
            return;

        m_sceneRenderer->startProbeFill();
        m_wasFilling = isFilling();
    }

    void LightProbeFill::stop()
    {
        if(m_sceneRenderer)
            m_sceneRenderer->stopProbeFill();
    }

    bool LightProbeFill::takeEnded()
    {
        const bool wasFilling = std::exchange(m_wasFilling, isFilling());

        return wasFilling && !m_wasFilling && getStatus().state != engine::ProbeFillStatus::State::Idle;
    }

    bool LightProbeFill::isFilling() const
    {
        return getStatus().isFilling();
    }

    engine::ProbeFillStatus LightProbeFill::getStatus() const
    {
        return m_sceneRenderer ? m_sceneRenderer->getProbeFillStatus() : engine::ProbeFillStatus{};
    }

    std::string LightProbeFill::describe() const
    {
        using State = engine::ProbeFillStatus::State;

        const engine::ProbeFillStatus status = getStatus();
        const std::string obstacle = findObstacle();

        if(!status.isFilling() && !obstacle.empty())
            return obstacle;

        const engine::SceneRenderer::Stats& stats = m_sceneRenderer->getStats();
        const std::string size = formatBytes(stats.savedProbes > 0 ? stats.savedProbeBytes : stats.probeCacheBytes);

        switch(status.state)
        {
            case State::Filling:
                if(status.filledPlaces < status.foundPlaces)
                    return std::format("{} of {} places so far", status.filledPlaces, status.foundPlaces);

                return std::format("Looking for closed rooms, {} left", status.uncheckedPlaces);
            case State::Lighting:
                return std::format("Light of {} of {} places", status.litPlaces, status.filledPlaces);
            case State::Finished:
                if(m_document.getPath().empty())
                    return std::format("{} places filled, save the scene", status.filledPlaces);

                return std::format("All {} places filled, {}", status.filledPlaces, size);
            case State::Stopped:
                if(status.litPlaces > 0)
                    return std::format("Stopped at the light of {} of {} places", status.litPlaces, status.filledPlaces);

                return std::format("Stopped at {} of {} places", status.filledPlaces, status.foundPlaces);
            case State::MemoryFull:
                return std::format("Memory is full: {} of {} places", status.filledPlaces, status.foundPlaces);
            case State::DiskFull:
                return std::format("Could not save: {} of {} places", status.filledPlaces, status.foundPlaces);
            case State::Idle:
                break;
        }

        if(stats.savedProbes > 0)
            return std::format("{} places saved, {}", stats.savedProbes, size);

        return std::format("{} places remembered, {}", stats.cachedProbes, size);
    }

    std::optional<engine::LoadProgress> LightProbeFill::getProgress() const
    {
        const engine::ProbeFillStatus status = getStatus();

        if(!status.isFilling())
            return std::nullopt;

        if(status.state == engine::ProbeFillStatus::State::Lighting)
            return engine::LoadProgress{.step = "Calculating light", .fraction = static_cast<float>(status.litPlaces) / static_cast<float>(std::max(status.filledPlaces, 1u))};

        const uint32_t all = std::max(status.foundPlaces + status.uncheckedPlaces, 1u);
        return engine::LoadProgress{.step = "Filling light probes", .fraction = static_cast<float>(status.filledPlaces) / static_cast<float>(all)};
    }
} //namespace vlx::editor
