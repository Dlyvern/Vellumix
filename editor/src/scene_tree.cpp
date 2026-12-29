#include "scene_tree.hpp"

#include "icons.hpp"

#include "engine/components/name.hpp"

#include <algorithm>
#include <format>
#include <optional>
#include <utility>

namespace vlx::editor
{
    SceneTree::SceneTree(ui::TreeView& view) : m_view(view)
    {

    }

    bool SceneTree::update(engine::Scene* scene)
    {
        const uint64_t revision = scene ? scene->getRevision() : 0;

        if(scene == m_scene && revision == m_revision)
            return false;

        if(!scene)
        {
            clear();
            return true;
        }

        const auto changes = scene == m_scene ? scene->getChangesSince(m_revision) : std::nullopt;
        m_scene = scene;
        m_revision = revision;

        if(!changes || !showChanges(*changes))
            showAll();

        return true;
    }

    void SceneTree::updateLook(engine::Entity entity)
    {
        if(ui::TreeItem* item = findItem(entity))
            showLook(*item, entity);
    }

    void SceneTree::requestFullUpdate()
    {
        m_revision = 0;
    }

    void SceneTree::clear()
    {
        m_view.clear();
        m_items.clear();
        m_changedParents.clear();
        m_scene = nullptr;
        m_revision = 0;
    }

    engine::Entity SceneTree::getEntity(const ui::TreeItem* item) const
    {
        return item ? engine::Entity(m_scene, toId(item->getId())) : engine::Entity{};
    }

    ui::TreeItem* SceneTree::findItem(engine::Entity entity) const
    {
        const auto item = m_items.find(toKey(entity.getId()));
        return item == m_items.end() ? nullptr : item->second;
    }

    size_t SceneTree::getItemCount() const
    {
        return m_items.size();
    }

    void SceneTree::showAll()
    {
        std::vector<engine::Entity> entities;
        entities.reserve(m_scene->getEntityCount());

        const auto collect = [&entities](engine::Entity entity) { entities.push_back(entity); };
        m_scene->eachRoot(collect);

        for(size_t i = 0; i < entities.size(); ++i)
        {
            const engine::Entity entity = entities[i];
            entity.eachChild(collect);
        }

        for(const engine::Entity entity : entities)
            showEntity(entity);

        std::vector<engine::EntityId> destroyed;

        for(const auto& [key, item] : m_items)
            if(!getEntity(item).isValid())
                destroyed.push_back(toId(key));

        removeItems(destroyed);
        showChangedParents();
    }

    bool SceneTree::showChanges(std::span<const engine::Scene::Change> changes)
    {
        std::vector<engine::EntityId> destroyed;

        for(const engine::Scene::Change& change : changes)
        {
            const engine::Entity entity(m_scene, change.entity);

            if(!entity.isValid())
                destroyed.push_back(change.entity);
            else if(!showEntity(entity))
                return false;
        }

        removeItems(destroyed);
        showChangedParents();
        return true;
    }

    ui::TreeItem* SceneTree::showEntity(engine::Entity entity)
    {
        const engine::Entity parent = entity.getParent();
        ui::TreeItem* parentItem = nullptr;

        if(parent.isValid())
        {
            parentItem = findItem(parent);

            if(!parentItem)
                parentItem = showEntity(parent);

            if(!parentItem)
                return nullptr;
        }

        ui::TreeItem* item = findItem(entity);

        if(!item)
        {
            const uint64_t key = toKey(entity.getId());
            item = parentItem ? &parentItem->addItem("") : &m_view.addItem("");
            item->setId(key);
            m_items.emplace(key, item);
        }

        if(ui::TreeItem* previous = item->getParent(); previous != parentItem)
        {
            item->setParent(parentItem);

            if(item->getParent() != parentItem)
                return nullptr;

            m_changedParents.insert(previous ? previous->getId() : toKey({}));
        }

        m_changedParents.insert(toKey(parent.getId()));
        showLook(*item, entity);
        return item;
    }

    void SceneTree::showLook(ui::TreeItem& item, engine::Entity entity)
    {
        const auto* name = entity.get<engine::components::Name>();
        const bool isNamed = name && !name->value.empty();

        item.setText(isNamed ? name->value : std::format("Entity {}", entity.getId().index));
        item.setDim(!isNamed);
        item.setIcon(icons::find(entity));
    }

    void SceneTree::showChangedParents()
    {
        for(const uint64_t key : std::exchange(m_changedParents, {}))
        {
            const engine::Entity parent(m_scene, toId(key));
            ui::TreeItem* item = findItem(parent);

            if(item)
                showLook(*item, parent);

            if(item || !parent.getId().valid())
                showOrder(item, parent);
        }
    }

    void SceneTree::showOrder(ui::TreeItem* parentItem, engine::Entity parent)
    {
        std::vector<uint64_t> order;
        const auto collect = [&order](engine::Entity child) { order.push_back(toKey(child.getId())); };

        if(parentItem)
            parent.eachChild(collect);
        else
            m_scene->eachRoot(collect);

        size_t index = 0;

        const auto isInPlace = [&](uint64_t key)
        {
            const ui::TreeItem& item = parentItem ? parentItem->getChild(index) : m_view.getItem(index);
            ++index;
            return item.getId() == key;
        };

        if(std::ranges::all_of(order, isInPlace))
            return;

        std::unordered_map<uint64_t, size_t> places;

        for(size_t i = 0; i < order.size(); ++i)
            places.emplace(order[i], i);

        m_view.sortItems(parentItem, [&places](const ui::TreeItem& first, const ui::TreeItem& second)
        {
            return places[first.getId()] < places[second.getId()];
        });
    }

    void SceneTree::removeItems(const std::vector<engine::EntityId>& entities)
    {
        std::vector<ui::TreeItem*> removed;

        for(const engine::EntityId entity : entities)
        {
            const auto entry = m_items.find(toKey(entity));

            if(entry == m_items.end())
                continue;

            const ui::TreeItem* parent = entry->second->getParent();

            if(!parent || getEntity(parent).isValid())
            {
                m_changedParents.insert(parent ? parent->getId() : toKey({}));
                removed.push_back(entry->second);
            }

            m_items.erase(entry);
        }

        m_view.removeItems(removed);
    }

    uint64_t SceneTree::toKey(engine::EntityId id)
    {
        return (static_cast<uint64_t>(id.generation) << 32) | id.index;
    }

    engine::EntityId SceneTree::toId(uint64_t key)
    {
        return {static_cast<uint32_t>(key), static_cast<uint32_t>(key >> 32)};
    }
} //namespace vlx::editor
