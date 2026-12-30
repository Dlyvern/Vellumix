#ifndef VLX_EDITOR_HISTORY_CHANGE_HPP
#define VLX_EDITOR_HISTORY_CHANGE_HPP

namespace vlx::editor::history
{
    /// @brief One reversible edit of editor state, stored in History.
    ///
    /// A Change remembers both the old and the new state, so it can be put back and done again.
    /// There is one Change type per kind of state change (a transform value, a component, an entity),
    /// not one per editor action. Actions are plain functions that go through History.
    ///
    /// A Change is created after its edit is already applied, so the first call History makes is
    /// either undo() or absorb().
    class Change
    {
    public:
        virtual ~Change() = default;

        /// @brief Restores the state from before the edit.
        /// @note Must do nothing if the target no longer exists (for example a destroyed entity).
        virtual void undo() = 0;

        /// @brief Applies the edit again after undo().
        /// @note Must do nothing if the target no longer exists.
        virtual void redo() = 0;

        /// @brief Tries to merge a newer change into this one.
        ///
        /// Called while an undo step is still open (during a drag or while typing), so many small
        /// edits of the same target become one change: this keeps its own "before" state and takes
        /// the "after" state of @p newer.
        ///
        /// @param newer A change recorded later in the same open step.
        /// @return true if @p newer was merged and can be discarded, false if it must be stored separately.
        virtual bool absorb(const Change& newer) = 0;

        virtual bool hasTarget() const { return true; }
    };
} //vlx::editor::history

#endif //VLX_EDITOR_HISTORY_CHANGE_HPP
