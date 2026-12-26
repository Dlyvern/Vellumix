#ifndef VLX_EDITOR_HIERARCHY_VIEW_HPP
#define VLX_EDITOR_HIERARCHY_VIEW_HPP

#include "history/history.hpp"
#include "scene_selection.hpp"

#include "engine/model_loader.hpp"
#include "engine/scene.hpp"
#include "vellumix/ui/label.hpp"
#include "vellumix/ui/menu.hpp"
#include "vellumix/ui/text_field.hpp"
#include "vellumix/ui/tree_view.hpp"
#include "vellumix/ui/widget.hpp"

#include <cstddef>
#include <cstdint>
#include <functional>
#include <string>
#include <unordered_map>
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

        void clear();
        void showScene();
        void showChildren(ui::TreeItem* parent, const std::vector<engine::Entity>& entities);
        void showEntity(ui::TreeItem& item, engine::Entity entity);
        void removeMissing();
        void updateFilter();
        void updateFooter();

        void createEntity(engine::Primitive primitive, engine::Entity parent);
        void moveItems(const std::vector<ui::TreeItem*>& items);
        void rename(ui::TreeItem& item);
        void removeSelected();
        void openMenu(ui::TreeItem* item, math::Vec2 position);

        engine::Entity getEntity(const ui::TreeItem* item) const;
        ui::TreeItem* findItem(engine::Entity entity) const;
        bool matches(const ui::TreeItem& item) const;

        SceneSelection& m_selection;
        engine::ModelLoader& m_models;
        history::History& m_history;

        engine::Scene* m_scene{nullptr};
        uint64_t m_revision{0};
        engine::Entity m_shown;
        std::unordered_map<uint64_t, ui::TreeItem*> m_items;

        ui::TextField* m_search{nullptr};
        ui::TreeView* m_tree{nullptr};
        ui::Label* m_footer{nullptr};
        ui::Action* m_remove{nullptr};
        ui::Action* m_unparent{nullptr};
        ui::Menu* m_itemMenu{nullptr};
        ui::Menu* m_sceneMenu{nullptr};
        Filter m_filter{Filter::All};
    };
} //namespace vlx::editor

#endif //VLX_EDITOR_HIERARCHY_VIEW_HPP
