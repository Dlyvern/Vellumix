#ifndef VLX_EDITOR_SCENE_TREE_HPP
#define VLX_EDITOR_SCENE_TREE_HPP

#include "engine/scene.hpp"

#include "vellumix/ui/tree_view.hpp"

#include <cstddef>
#include <cstdint>
#include <span>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace vlx::editor
{
    class SceneTree
    {
    public:
        explicit SceneTree(ui::TreeView& view);

        bool update(engine::Scene* scene);
        void updateLook(engine::Entity entity);
        void requestFullUpdate();
        void clear();

        engine::Entity getEntity(const ui::TreeItem* item) const;
        ui::TreeItem* findItem(engine::Entity entity) const;
        size_t getItemCount() const;

    private:
        void showAll();
        bool showChanges(std::span<const engine::Scene::Change> changes);
        ui::TreeItem* showEntity(engine::Entity entity);
        void showLook(ui::TreeItem& item, engine::Entity entity);
        void showChangedParents();
        void showOrder(ui::TreeItem* parentItem, engine::Entity parent);
        void removeItems(const std::vector<engine::EntityId>& entities);

        static uint64_t toKey(engine::EntityId id);
        static engine::EntityId toId(uint64_t key);

        ui::TreeView& m_view;
        engine::Scene* m_scene{nullptr};
        uint64_t m_revision{0};
        std::unordered_map<uint64_t, ui::TreeItem*> m_items;
        std::unordered_set<uint64_t> m_changedParents;
    };
} //namespace vlx::editor

#endif //VLX_EDITOR_SCENE_TREE_HPP
