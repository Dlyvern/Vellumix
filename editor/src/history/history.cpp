#include "history/history.hpp"
#include "history/parent_change.hpp"
#include "history/transform_change.hpp"

namespace vlx::editor::history
{
    namespace
    {
        const std::string k_noLabel;
    } //namespace

    void History::set(engine::Entity entity, const engine::components::Transform& value, std::string_view label)
    {
        if(!entity.isValid())
            return;

        const engine::components::Transform& live = entity.transform();

        if(live == value)
            return;

        auto change = std::make_unique<TransformChange>(entity, live, value);
        change->redo();
        record(std::move(change), label);
    }

    bool History::setParent(engine::Entity entity, engine::Entity parent, std::string_view label)
    {
        if(!entity.isValid())
            return false;

        const engine::Entity current = entity.getParent();

        if(current.getScene() == parent.getScene() && current.getId() == parent.getId())
            return false;

        const ParentChange::State before = ParentChange::capture(entity);

        if(!entity.setParent(parent))
            return false;

        record(std::make_unique<ParentChange>(entity, before, ParentChange::capture(entity)), label);
        return true;
    }

    void History::push(std::unique_ptr<Change> change, std::string_view label)
    {
        if(change)
            record(std::move(change), label);
    }

    void History::record(std::unique_ptr<Change> change, std::string_view label)
    {
        ++m_revision;
        m_redo.clear();

        if(!m_open)
        {
            if(m_undo.size() >= k_maxSteps)
                m_undo.erase(m_undo.begin());

            m_undo.push_back(Step{std::string(label), {}});
            m_open = true;
        }

        Step& step = m_undo.back();

        for(auto& existing : step.changes)
            if(existing->absorb(*change))
                return;

        step.changes.push_back(std::move(change));
    }

    void History::endFrame(bool interacting)
    {
        if(!interacting)
            m_open = false;
    }

    void History::undo()
    {
        if(m_open || m_undo.empty())
            return;

        ++m_revision;

        Step step = std::move(m_undo.back());
        m_undo.pop_back();

        for(auto it = step.changes.rbegin(); it != step.changes.rend(); ++it)
            (*it)->undo();

        m_redo.push_back(std::move(step));
    }

    void History::redo()
    {
        if(m_open || m_redo.empty())
            return;

        ++m_revision;

        Step step = std::move(m_redo.back());
        m_redo.pop_back();

        for(auto& change : step.changes)
            change->redo();

        m_undo.push_back(std::move(step));
    }

    bool History::canUndo() const
    {
        return !m_open && !m_undo.empty();
    }

    bool History::canRedo() const
    {
        return !m_open && !m_redo.empty();
    }

    const std::string& History::getUndoLabel() const
    {
        return m_undo.empty() ? k_noLabel : m_undo.back().label;
    }

    const std::string& History::getRedoLabel() const
    {
        return m_redo.empty() ? k_noLabel : m_redo.back().label;
    }

    void History::clear()
    {
        ++m_revision;
        m_undo.clear();
        m_redo.clear();
        m_open = false;
    }

    void History::removeLost()
    {
        const size_t undoCount = m_undo.size();

        const auto removeFrom = [](std::vector<Step>& steps)
        {
            for(Step& step : steps)
                std::erase_if(step.changes, [](const std::unique_ptr<Change>& change) { return !change->hasTarget(); });
        };

        removeFrom(m_undo);
        removeFrom(m_redo);

        if(m_open && m_undo.back().changes.empty())
            m_open = false;

        std::erase_if(m_undo, [](const Step& step) { return step.changes.empty(); });
        std::erase_if(m_redo, [](const Step& step) { return step.changes.empty(); });

        if(m_undo.size() != undoCount)
            ++m_revision;
    }

    uint64_t History::getRevision() const
    {
        return m_revision;
    }
} //namespace vlx::editor::history
