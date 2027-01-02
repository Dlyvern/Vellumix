#ifndef VLX_EDITOR_HIERARCHY_VIEW_HPP
#define VLX_EDITOR_HIERARCHY_VIEW_HPP

#include "history/history.hpp"
#include "scene_selection.hpp"
#include "scene_tree.hpp"

#include "engine/model_loader.hpp"
#include "engine/scene.hpp"
#include "vellumix/ui/label.hpp"
#include "vellumix/ui/menu.hpp"
#include "vellumix/ui/text_field.hpp"
#include "vellumix/ui/tree_view.hpp"
#include "vellumix/ui/widget.hpp"

#include <cstdint>
#include <functional>
#include <optional>
#include <vector>

namespace vlx::editor
{
    class HierarchyView : public ui::Widget
    {
    public:
        HierarchyView(SceneSelection& selection, engine::ModelLoader& models, history::History& history);

        void update();
        void updateName(engine::Entity entity);

        std::function<void()> onFocusRequested;

    private:
        enum class Filter
        {
            All,
            Meshes,
            Lights
        };

        void addToolbar();
        void addTree();
        void addMenus();
        void addCreateItems(ui::Menu& menu, bool asChild);
        void addTerrainItems(ui::Menu& menu);

        void updateFilter();
        void updateFooter();

        void createEntity(engine::Primitive primitive, engine::Entity parent);
        void createTerrain();
        void createTerrainShape();
        engine::Entity findTerrain() const;
        void moveItems(const std::vector<ui::TreeItem*>& items);
        void rename(ui::TreeItem& item);
        void removeSelected();
        void openMenu(ui::TreeItem* item, math::Vec2 position);

        bool matches(const ui::TreeItem& item) const;

        SceneSelection& m_selection;
        engine::ModelLoader& m_models;
        history::History& m_history;

        uint32_t m_sceneSwitchCount{0};
        engine::Entity m_shown;

        ui::TextField* m_search{nullptr};
        ui::TreeView* m_tree{nullptr};
        std::optional<SceneTree> m_sceneTree;
        ui::Label* m_footer{nullptr};
        ui::Action* m_remove{nullptr};
        ui::Action* m_unparent{nullptr};
        ui::Menu* m_itemMenu{nullptr};
        ui::Menu* m_sceneMenu{nullptr};
        Filter m_filter{Filter::All};
    };
} //namespace vlx::editor

#endif //VLX_EDITOR_HIERARCHY_VIEW_HPP
