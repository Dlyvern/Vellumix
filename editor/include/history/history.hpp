#ifndef VLX_EDITOR_HISTORY_HISTORY_HPP
#define VLX_EDITOR_HISTORY_HISTORY_HPP

#include "change.hpp"

#include "engine/scene.hpp"
#include "engine/components/transform.hpp"

#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace vlx::editor::history
{
    /// @brief The editor's undo/redo stack.
    ///
    /// Every undoable edit goes through History instead of writing to the scene directly.
    /// Edits are grouped into steps automatically: everything recorded until the current input
    /// gesture ends (a gizmo drag, a field drag, typing) becomes one step, so call sites never
    /// open or close anything. One step is one Ctrl+Z.
    ///
    /// @code
    /// engine::components::Transform transform = entity.transform();
    /// transform.position.y = 0.0f;
    /// history.set(entity, transform, "Snap to Ground");
    /// @endcode
    class History
    {
    public:
        /// @brief Sets an entity's transform and records the change.
        ///
        /// Does nothing if @p entity is invalid or @p value equals the current transform.
        /// Repeated calls for the same entity during one gesture merge into a single change.
        ///
        /// @param entity The entity to edit.
        /// @param value The new transform.
        /// @param label Name of the step, shown as "Undo <label>". Only the first label of a step is kept.
        void set(engine::Entity entity, const engine::components::Transform& value, std::string_view label);

        /// @brief Moves an entity under another parent and records the change.
        ///
        /// The entity keeps its place in the world. Its children move with it.
        ///
        /// @param entity The entity to move.
        /// @param parent The new parent, or an empty Entity to make it a root.
        /// @param label Name of the step, shown as "Undo <label>".
        /// @return false if nothing changed, for example because @p parent is inside @p entity.
        bool setParent(engine::Entity entity, engine::Entity parent, std::string_view label);

        /// @brief Records a custom change that has already been applied.
        ///
        /// For edits that the built-in setters do not cover. The change joins the open step,
        /// or starts a new one.
        ///
        /// @param change The applied change. Ignored if null.
        /// @param label Name of the step, shown as "Undo <label>".
        void push(std::unique_ptr<Change> change, std::string_view label);

        /// @brief Closes the open step once the user is no longer interacting.
        ///
        /// Call once per frame, after all panels have handled the input.
        ///
        /// @param interacting true while a gesture is in progress, for example
        ///        while the left mouse button is held down.
        void endFrame(bool interacting);

        /// @brief Reverts the most recent step and moves it to the redo stack.
        /// @note Does nothing while a step is open or there is nothing to undo.
        void undo();

        /// @brief Re-applies the most recently undone step.
        /// @note Does nothing while a step is open or there is nothing to redo.
        void redo();

        /// @return true if undo() would do something.
        bool canUndo() const;

        /// @return true if redo() would do something.
        bool canRedo() const;

        /// @return Label of the step undo() would revert, or an empty string.
        const std::string& getUndoLabel() const;

        /// @return Label of the step redo() would re-apply, or an empty string.
        const std::string& getRedoLabel() const;

        /// @brief Drops all steps, for example when the scene changes.
        void clear();

        void removeLost();

        uint64_t getRevision() const;

    private:
        /// @brief One undo step: everything recorded during one gesture.
        struct Step
        {
            std::string label;
            std::vector<std::unique_ptr<Change>> changes;
        };

        /// @brief Oldest steps are dropped beyond this count.
        static constexpr std::size_t k_maxSteps = 256;

        /// @brief Adds a change to the open step, or opens a new one. Clears the redo stack.
        void record(std::unique_ptr<Change> change, std::string_view label);

        std::vector<Step> m_undo;
        std::vector<Step> m_redo;

        /// @brief true while the last step still accepts changes (a gesture is in progress).
        bool m_open{false};

        uint64_t m_revision{0};
    };
} //namespace vlx::editor::history

#endif //VLX_EDITOR_HISTORY_HISTORY_HPP
