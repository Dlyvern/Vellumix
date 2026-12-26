#include "hierarchy_view.hpp"

#include "icons.hpp"

#include "engine/components/light.hpp"
#include "engine/components/name.hpp"
#include "engine/components/static_mesh.hpp"

#include "vellumix/core/text.hpp"
#include "vellumix/platform/input.hpp"
#include "vellumix/ui/action.hpp"
#include "vellumix/ui/button.hpp"
#include "vellumix/ui/combo_box.hpp"
#include "vellumix/ui/separator.hpp"

#include <algorithm>
#include <format>
#include <utility>

namespace vlx::editor
{
    namespace
    {
        uint64_t toKey(engine::EntityId id)
        {
            return (static_cast<uint64_t>(id.generation) << 32) | id.index;
        }

        std::string withSeparators(size_t value)
        {
            std::string digits = std::to_string(value);

            for(int i = static_cast<int>(digits.size()) - 3; i > 0; i -= 3)
                digits.insert(static_cast<size_t>(i), ",");

            return digits;
        }
    } //namespace

    HierarchyView::HierarchyView(SceneSelection& selection, engine::ModelLoader& models, history::History& history) : m_selection(selection), m_models(models), m_history(history)
    {
        constexpr float k_gap = 6.0f;
        constexpr float k_padding = 8.0f;

        setLayout({ui::Direction::Column, k_gap, math::Vec2(k_padding)});

        addToolbar();
        addTree();
        addMenus();

        add<ui::Separator>();
        m_footer = &add<ui::Label>("");
        m_footer->setStyle(ui::TextStyle::Dim);
    }

    void HierarchyView::update()
    {
        engine::Scene* scene = m_selection.getScene();
        const uint64_t revision = scene ? scene->getRevision() : 0;

        if(scene != m_scene)
            clear();

        const bool changed = scene != m_scene || revision != m_revision;
        m_scene = scene;
        m_revision = revision;

        if(changed && m_scene)
            showScene();

        const engine::Entity selected = m_selection.getEntity();

        if(selected != m_shown)
            m_tree->setSelected(findItem(selected));

        if(changed || selected != m_shown)
        {
            m_shown = selected;
            updateFooter();
        }
    }

    void HierarchyView::updateName(engine::Entity entity)
    {
        if(ui::TreeItem* item = findItem(entity))
            showEntity(*item, entity);
    }

    void HierarchyView::addToolbar()
    {
        constexpr float k_filterWidth = 92.0f;

        auto& bar = add<ui::Widget>();
        bar.setLayout({ui::Direction::Row, 6.0f});

        m_search = &bar.add<ui::TextField>();
        m_search->setPlaceholder("Search...");
        m_search->setStretch(1.0f);
        m_search->onChanged = [this](const std::string&) { updateFilter(); };

        auto& filter = bar.add<ui::ComboBox>();
        filter.setItems({"All", "Meshes", "Lights"});
        filter.setSize({k_filterWidth, 0.0f});
        filter.onSelected = [this](size_t index)
        {
            m_filter = static_cast<Filter>(index);
            updateFilter();
        };

        auto& create = bar.add<ui::Button>("");
        create.setIcon(icons::drawPlus);
        create.setTooltip("Create entity");

        auto& menu = create.add<ui::Menu>();
        addCreateItems(menu, false);
        create.onClicked = [&menu] { menu.openBelow(); };
    }

    void HierarchyView::addTree()
    {
        m_tree = &add<ui::TreeView>();
        m_tree->setStretch(1.0f);
        m_tree->setMovable(true);
        m_tree->setCountsVisible(true);

        m_tree->onSelected = [this](ui::TreeItem* item)
        {
            m_shown = getEntity(item);
            m_selection.select(m_shown);
            updateFooter();
        };

        m_tree->onActivated = [this](ui::TreeItem&)
        {
            if(onFocusRequested)
                onFocusRequested();
        };

        m_tree->onMoved = [this](const std::vector<ui::TreeItem*>& items) { moveItems(items); };
        m_tree->onRenamed = [this](ui::TreeItem& item, const std::string&) { rename(item); };
        m_tree->onMenuRequested = [this](ui::TreeItem* item, math::Vec2 position) { openMenu(item, position); };
    }

    void HierarchyView::addMenus()
    {
        m_remove = &m_tree->addAction("Delete", {platform::Key::Delete});
        m_remove->onTriggered = [this] { removeSelected(); };

        m_unparent = &m_tree->addAction("Unparent");
        m_unparent->onTriggered = [this] { m_history.setParent(m_selection.getEntity(), {}, "Change Parent"); };

        m_itemMenu = &m_tree->add<ui::Menu>();
        addCreateItems(m_itemMenu->addMenu("Create Child"), true);
        m_itemMenu->addItem("Rename", "F2").onClicked = [this]
        {
            if(ui::TreeItem* item = m_tree->getSelected())
                m_tree->startRename(*item);
        };
        m_itemMenu->addItem(*m_unparent);
        m_itemMenu->addSeparator();
        m_itemMenu->addItem(*m_remove);

        m_sceneMenu = &m_tree->add<ui::Menu>();
        addCreateItems(*m_sceneMenu, false);
    }

    void HierarchyView::addCreateItems(ui::Menu& menu, bool asChild)
    {
        const auto addItem = [&](std::string text, engine::Primitive primitive)
        {
            menu.addItem(std::move(text)).onClicked = [this, primitive, asChild]
            {
                createEntity(primitive, asChild ? m_selection.getEntity() : engine::Entity{});
            };
        };

        addItem("Create Empty", engine::Primitive::None);
        addItem("Create Cube", engine::Primitive::Cube);
        addItem("Create Sphere", engine::Primitive::Sphere);
    }

    void HierarchyView::clear()
    {
        m_items.clear();
        m_tree->clear();
        m_shown = {};
    }

    void HierarchyView::showScene()
    {
        if(!std::ranges::any_of(m_items, [this](const auto& entry) { return getEntity(entry.second).isValid(); }))
            clear();

        std::vector<engine::Entity> roots;
        m_scene->eachRoot([&roots](engine::Entity entity) { roots.push_back(entity); });

        showChildren(nullptr, roots);
        removeMissing();
    }

    void HierarchyView::showChildren(ui::TreeItem* parent, const std::vector<engine::Entity>& entities)
    {
        for(size_t i = 0; i < entities.size(); ++i)
        {
            const engine::Entity entity = entities[i];
            const uint64_t key = toKey(entity.getId());
            ui::TreeItem* item = findItem(entity);

            if(!item)
            {
                item = parent ? &parent->addItem("") : &m_tree->addItem("");
                item->setId(key);
                m_items.emplace(key, item);
            }

            if(item->getParent() != parent)
                item->setParent(parent);

            if(&(parent ? parent->getChild(i) : m_tree->getItem(i)) != item)
                item->setIndex(i);

            showEntity(*item, entity);

            if(entity.getChildCount() == 0)
                continue;

            std::vector<engine::Entity> children;
            children.reserve(entity.getChildCount());
            entity.eachChild([&children](engine::Entity child) { children.push_back(child); });
            showChildren(item, children);
        }
    }

    void HierarchyView::showEntity(ui::TreeItem& item, engine::Entity entity)
    {
        const auto* name = entity.get<engine::components::Name>();
        const bool isNamed = name && !name->value.empty();

        item.setText(isNamed ? name->value : std::format("Entity {}", entity.getId().index));
        item.setDim(!isNamed);
        item.setIcon(icons::find(entity));
    }

    void HierarchyView::removeMissing()
    {
        std::vector<ui::TreeItem*> removed;

        std::erase_if(m_items, [&](const auto& entry)
        {
            ui::TreeItem* item = entry.second;

            if(getEntity(item).isValid())
                return false;

            if(!item->getParent() || getEntity(item->getParent()).isValid())
                removed.push_back(item);

            return true;
        });

        for(ui::TreeItem* item : removed)
            item->remove();
    }

    void HierarchyView::updateFilter()
    {
        if(m_filter == Filter::All && m_search->getText().empty())
            m_tree->setFilter(nullptr);
        else
            m_tree->setFilter([this](const ui::TreeItem& item) { return matches(item); });

        updateFooter();
    }

    void HierarchyView::updateFooter()
    {
        std::string text = withSeparators(m_items.size()) + (m_items.size() == 1 ? " entity" : " entities");

        if(m_tree->isFiltered())
            text = withSeparators(m_tree->getMatchCount()) + " of " + text;

        if(m_shown.isValid())
            text += " \xC2\xB7 1 selected";

        m_footer->setText(std::move(text));
    }

    void HierarchyView::createEntity(engine::Primitive primitive, engine::Entity parent)
    {
        if(!m_scene)
            return;

        std::string name = "Entity";

        if(primitive == engine::Primitive::Cube)
            name = "Cube";
        else if(primitive == engine::Primitive::Sphere)
            name = "Sphere";

        engine::Entity entity = m_scene->createEntity();
        entity.setParent(parent);
        entity.transform() = {};
        entity.add<engine::components::Name>(engine::components::Name{std::move(name)});

        if(primitive != engine::Primitive::None)
            entity.add<engine::components::StaticMesh>(engine::components::StaticMesh{m_models.loadPrimitive(primitive)});

        m_selection.select(entity);
    }

    void HierarchyView::moveItems(const std::vector<ui::TreeItem*>& items)
    {
        for(const ui::TreeItem* item : items)
            if(!m_history.setParent(getEntity(item), getEntity(item->getParent()), "Change Parent"))
                m_revision = 0;
    }

    void HierarchyView::rename(ui::TreeItem& item)
    {
        engine::Entity entity = getEntity(&item);

        if(!entity.isValid())
            return;

        if(auto* name = entity.get<engine::components::Name>())
            name->value = item.getText();
        else
            entity.add<engine::components::Name>(engine::components::Name{item.getText()});

        item.setDim(false);
    }

    void HierarchyView::removeSelected()
    {
        engine::Entity entity = m_selection.getEntity();
        m_selection.clear();
        entity.destroy();
    }

    void HierarchyView::openMenu(ui::TreeItem* item, math::Vec2 position)
    {
        if(!item)
        {
            m_sceneMenu->openAt(position);
            return;
        }

        m_unparent->setEnabled(item->getParent() != nullptr);
        m_remove->setText(item->getChildCount() > 0 ? "Delete with Children" : "Delete");
        m_itemMenu->openAt(position);
    }

    engine::Entity HierarchyView::getEntity(const ui::TreeItem* item) const
    {
        if(!item)
            return {};

        engine::EntityId id;
        id.index = static_cast<uint32_t>(item->getId());
        id.generation = static_cast<uint32_t>(item->getId() >> 32);
        return engine::Entity(m_scene, id);
    }

    ui::TreeItem* HierarchyView::findItem(engine::Entity entity) const
    {
        const auto item = m_items.find(toKey(entity.getId()));
        return item == m_items.end() ? nullptr : item->second;
    }

    bool HierarchyView::matches(const ui::TreeItem& item) const
    {
        namespace components = engine::components;
        engine::Entity entity = getEntity(&item);

        if(m_filter == Filter::Meshes && !entity.get<components::StaticMesh>())
            return false;

        if(m_filter == Filter::Lights && !entity.get<components::DirectionalLight>() && !entity.get<components::PointLight>() && !entity.get<components::SpotLight>())
            return false;

        return core::containsIgnoreCase(item.getText(), m_search->getText());
    }
} //namespace vlx::editor
