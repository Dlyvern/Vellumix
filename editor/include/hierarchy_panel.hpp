#ifndef VLX_EDITOR_HIERARCHY_PANEL_HPP
#define VLX_EDITOR_HIERARCHY_PANEL_HPP

#include "engine/scene.hpp"

#include <array>
#include <string>
#include <vector>

namespace vlx::editor
{
    class HierarchyPanel
    {
    public:
        void setScene(engine::Scene* scene);

        void draw(bool* open, engine::Entity& selected);
        bool takeFocusRequest();

    private:
        enum class Filter
        {
            All,
            Meshes
        };

        struct Row
        {
            engine::Entity entity;
            const std::string* name{nullptr};
            bool hasMesh{false};
        };

        void select(engine::Entity entity);
        void drawWindow(bool* open);
        void drawToolbar();
        void rebuildRows();
        void drawList();
        void drawRow(int index, int selectedRow);
        void drawFooter();
        void handleKeyboard(int selectedRow);
        void applyPendingActions();
        int findRow(engine::Entity entity) const;
        bool isFiltered() const;

        engine::Scene* m_scene{nullptr};
        engine::Entity m_selected;
        std::vector<Row> m_rows;
        std::array<char, 128> m_search{};
        Filter m_filter{Filter::All};
        bool m_scrollToSelected{false};
        bool m_createPending{false};
        bool m_focusRequested{false};
        engine::Entity m_deletePending;
    };
} //namespace vlx::editor

#endif //VLX_EDITOR_HIERARCHY_PANEL_HPP
