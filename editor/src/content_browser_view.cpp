#include "content_browser_view.hpp"

#include "format_bytes.hpp"
#include "icons.hpp"

#include "vellumix/core/path.hpp"
#include "vellumix/ui/slider.hpp"
#include "vellumix/ui/splitter.hpp"

#include <algorithm>
#include <format>
#include <system_error>
#include <utility>

namespace vlx::editor
{
    ContentBrowserView::ContentBrowserView(engine::assets::AssetDatabase& database, const engine::ModelLoader& models, SceneDocument& document, AssetPictures& pictures) : m_database(database), m_models(models), m_document(document), m_pictures(pictures)
    {
        constexpr float k_gap = 6.0f;
        constexpr float k_padding = 8.0f;
        constexpr float k_treeWidth = 200.0f;

        setLayout({ui::Direction::Column, 0.0f, math::Vec2(k_padding)});

        m_placeholder = &add<ui::Label>("No project is open");
        m_placeholder->setStyle(ui::TextStyle::Dim);

        m_browser = &add<ui::Widget>();
        m_browser->setLayout({ui::Direction::Column, k_gap});
        m_browser->setStretch(1.0f);
        m_browser->setVisible(false);

        addToolbar();

        auto& splitter = m_browser->add<ui::Splitter>();
        splitter.setStretch(1.0f);
        splitter.setMinSizes(100.0f, 160.0f);
        splitter.setSplit(k_treeWidth);
        addFolders(splitter.getFirst());
        addTiles(splitter.getSecond());

        m_footer = &m_browser->add<ui::Label>("");
        m_footer->setStyle(ui::TextStyle::Dim);
        m_footer->setElide(ui::Elide::End);
    }

    void ContentBrowserView::setProject(const project::Project* project)
    {
        m_project = project;
        m_revision.reset();
        m_folders.clear();
        m_items.clear();
        m_shownPictures.forget();
        m_folderKeys.clear();
        m_folderItems.clear();
        m_history.assign(1, "");
        m_historyIndex = 0;
        m_current.clear();

        m_tree->clear();
        m_grid->clear();
        m_search->setText("");

        m_placeholder->setVisible(project == nullptr);
        m_browser->setVisible(project != nullptr);
    }

    void ContentBrowserView::setNewScriptAction(ui::Action& action)
    {
        m_newScript = &action;
    }

    void ContentBrowserView::showItem(const std::filesystem::path& path)
    {
        refresh();

        const std::string key = m_folders.getKey(path);
        const std::string folder = AssetFolders::getParent(key);

        if(!m_folders.contains(folder))
            return;

        goTo(folder);

        if(const auto item = std::ranges::find(m_items, key, &AssetFolders::Item::key); item != m_items.end())
            m_grid->setSelected(&m_grid->getItem(static_cast<size_t>(item - m_items.begin())));

        showFooter();
    }

    void ContentBrowserView::showProgress(bool visible)
    {
        if(!visible && !m_showsProgress)
            return;

        m_showsProgress = visible;

        const auto loading = visible ? m_models.getLoadingModels() : std::unordered_map<std::filesystem::path, float>();

        for(size_t i = 0; i < m_grid->getItemCount(); ++i)
        {
            ui::GridItem& tile = m_grid->getItem(i);
            const AssetFolders::Item& item = m_items[tile.getId()];

            if(item.type != AssetFolders::ItemType::Model)
                continue;

            const auto found = loading.find(item.path);
            tile.setProgress(found != loading.end() ? std::optional(found->second) : std::nullopt);
        }
    }

    void ContentBrowserView::update()
    {
        if(!m_project)
            return;

        m_import->setEnabled(!m_document.isLocked() && !AssetFolders::isInScripts(m_current));

        if(m_revision != m_database.getRevision())
            refresh();

        if(m_openScene != m_document.getPath() || m_defaultScene != m_project->defaultScene)
            showMarks();

        showPictures();
    }

    void ContentBrowserView::addToolbar()
    {
        constexpr float k_searchWidth = 200.0f;
        constexpr float k_sliderWidth = 100.0f;
        constexpr float k_minTileSize = 64.0f;
        constexpr float k_maxTileSize = 160.0f;

        auto& bar = m_browser->add<ui::Widget>();
        bar.setLayout({ui::Direction::Row, 6.0f, {}, ui::Align::Center});

        m_back = &addStep(bar, icons::drawArrowLeft, "Back");
        m_back->onClicked = [this] { goThroughHistory(-1); };

        m_forward = &addStep(bar, icons::drawArrowRight, "Forward");
        m_forward->onClicked = [this] { goThroughHistory(1); };

        m_up = &addStep(bar, icons::drawArrowUp, "Up");
        m_up->onClicked = [this] { goTo(AssetFolders::getParent(m_current)); };

        m_path = &bar.add<PathBar>();
        m_path->setStretch(1.0f);
        m_path->onClicked = [this](const std::string& key) { goTo(key); };

        m_import = &bar.add<ui::Button>("Import");
        m_import->setTooltip("Choose a model on this computer and copy it into the open folder");
        m_import->onClicked = [this]
        {
            if(onImportRequested)
                onImportRequested(getCurrentFolder());
        };

        auto& refreshButton = bar.add<ui::Button>("Refresh");
        refreshButton.setTooltip("Look for new and moved files in the assets and scripts folders");
        refreshButton.onClicked = [this] { m_database.scan(m_project->getAssetsDirectory()); };

        m_search = &bar.add<ui::TextField>();
        m_search->setSize({k_searchWidth, 0.0f});
        m_search->onChanged = [this](const std::string&) { showItems(); };

        auto& size = bar.add<ui::Slider>(k_minTileSize, k_maxTileSize);
        size.setStep(1.0f);
        size.setValue(k_tileSize);
        size.setSize({k_sliderWidth, 0.0f});
        size.setTooltip("Tile size");
        size.onChanged = [this](float tileSize) { m_grid->setTileSize(tileSize); };
    }

    void ContentBrowserView::addFolders(ui::Widget& parent)
    {
        m_tree = &parent.add<ui::TreeView>();
        m_tree->setStretch(1.0f);
        m_tree->onSelected = [this](const ui::TreeItem* item)
        {
            if(item)
                goTo(std::string(m_folderKeys[item->getId()]));
        };
    }

    void ContentBrowserView::addTiles(ui::Widget& parent)
    {
        constexpr float k_emptyPadding = 24.0f;

        m_grid = &parent.add<ui::GridView>();
        m_grid->setStretch(1.0f);
        m_grid->setTileSize(k_tileSize);
        m_grid->onSelected = [this](const ui::GridItem*) { showFooter(); };
        m_grid->onActivated = [this](const ui::GridItem& item) { activate(AssetFolders::Item(m_items[item.getId()])); };
        m_grid->onMenuRequested = [this](const ui::GridItem* item, math::Vec2 position)
        {
            const math::Vec2 inView = position + m_grid->getRootPosition() - getRootPosition();

            if(item)
                openMenu(AssetFolders::Item(m_items[item->getId()]), inView);
            else
                openFolderMenu(inView);
        };

        m_grid->onDragStarted = [this](const std::vector<ui::GridItem*>& tiles, ui::DragData& data)
        {
            const AssetFolders::Item& item = m_items[tiles.front()->getId()];

            if(item.type == AssetFolders::ItemType::Texture || item.type == AssetFolders::ItemType::Material)
                data.value = item;
        };

        m_menu = &add<ui::Menu>();

        m_empty = &parent.add<ui::Widget>();
        m_empty->setLayout({ui::Direction::Column, 0.0f, math::Vec2(k_emptyPadding), ui::Align::Center});
        m_empty->setStretch(1.0f);
        m_empty->setVisible(false);

        m_emptyText = &m_empty->add<ui::Label>("");
        m_emptyText->setStyle(ui::TextStyle::Dim);
    }

    ui::Button& ContentBrowserView::addStep(ui::Widget& parent, ui::IconFunction icon, std::string tooltip)
    {
        auto& button = parent.add<ui::Button>("");
        button.setIcon(icon);
        button.setTooltip(std::move(tooltip));
        return button;
    }

    void ContentBrowserView::refresh()
    {
        if(!m_project)
            return;

        m_revision = m_database.getRevision();
        m_folders.rebuild(m_database, m_project->getScriptsDirectory());

        while(!m_folders.contains(m_current))
            m_current = AssetFolders::getParent(m_current);

        cleanHistory();
        showFolders();
        showItems();
        showPath();
    }

    void ContentBrowserView::cleanHistory()
    {
        std::erase_if(m_history, [this](const std::string& key) { return !m_folders.contains(key); });
        m_history.erase(std::unique(m_history.begin(), m_history.end()), m_history.end());

        const auto current = std::find(m_history.rbegin(), m_history.rend(), m_current);

        if(current != m_history.rend())
        {
            m_historyIndex = static_cast<size_t>(m_history.rend() - current) - 1;
            return;
        }

        m_history.push_back(m_current);
        m_historyIndex = m_history.size() - 1;
    }

    void ContentBrowserView::showFolders()
    {
        std::vector<std::string> keys = m_folders.getKeys();

        if(keys == m_folderKeys)
            return;

        std::vector<std::string> open;

        for(const auto& [key, item] : m_folderItems)
            if(item->isOpen())
                open.push_back(key);

        m_tree->clear();
        m_folderItems.clear();
        m_folderKeys = std::move(keys);

        for(const char* key : {AssetFolders::k_contentKey, AssetFolders::k_scriptsKey})
        {
            addFolderItem(key, nullptr);
            m_folderItems.at(key)->setOpen(true);
        }

        for(const std::string& key : open)
            if(const auto item = m_folderItems.find(key); item != m_folderItems.end())
                item->second->setOpen(true);

        m_tree->setSelected(m_folderItems.at(m_current));
    }

    void ContentBrowserView::addFolderItem(const std::string& key, ui::TreeItem* parent)
    {
        const AssetFolders::Folder& folder = m_folders.get(key);
        ui::TreeItem& item = parent ? parent->addItem(folder.name) : m_tree->addItem(folder.name);
        item.setIcon(icons::drawFolder);
        item.setId(static_cast<uint64_t>(std::ranges::lower_bound(m_folderKeys, key) - m_folderKeys.begin()));
        m_folderItems.emplace(key, &item);

        for(const std::string& child : folder.folders)
            addFolderItem(child, &item);
    }

    void ContentBrowserView::showItems()
    {
        std::vector<AssetFolders::Item> items = m_folders.findItems(m_current, m_search->getText());

        if(items != m_items)
        {
            const ui::GridItem* selected = m_grid->getSelected();
            const std::string selectedKey = selected ? m_items[selected->getId()].key : std::string();

            m_items = std::move(items);
            m_shownPictures.forget();
            m_grid->clear();

            for(size_t i = 0; i < m_items.size(); ++i)
            {
                const AssetFolders::Item& item = m_items[i];
                ui::GridItem& tile = m_grid->addItem(item.name);
                tile.setId(i);
                tile.setTooltip(getTooltip(item));

                switch(item.type)
                {
                    case AssetFolders::ItemType::Folder:
                        tile.setNote("Folder");
                        tile.setIcon(icons::drawFolder);
                        break;

                    case AssetFolders::ItemType::Model:
                        tile.setNote("Model");
                        tile.setIcon(icons::drawModel);
                        break;

                    case AssetFolders::ItemType::Scene:
                        tile.setNote("Scene");
                        tile.setIcon(icons::drawScene);
                        break;

                    case AssetFolders::ItemType::Texture:
                        tile.setNote("Texture");
                        tile.setIcon(icons::drawTexture);
                        break;

                    case AssetFolders::ItemType::Material:
                        tile.setNote(m_database.isChildMaterial(item.path) ? "Child material" : "Material");
                        tile.setIcon(icons::drawMaterial);
                        break;

                    case AssetFolders::ItemType::Script:
                        tile.setNote("Script");
                        tile.setIcon(icons::drawScript);
                        break;
                }

                if(item.key == selectedKey)
                    m_grid->setSelected(&tile);
            }
        }

        m_grid->setVisible(!m_items.empty());
        m_empty->setVisible(m_items.empty());
        m_emptyText->setText(getEmptyText());

        showMarks();
        showFooter();
    }

    void ContentBrowserView::showPictures()
    {
        m_shownPictures.update(*m_grid, m_pictures, [this](size_t index)
        {
            const AssetFolders::Item& item = m_items[index];
            const bool hasPicture = item.type == AssetFolders::ItemType::Texture || item.type == AssetFolders::ItemType::Material;
            return hasPicture ? &item.path : nullptr;
        });
    }

    void ContentBrowserView::showMarks()
    {
        m_openScene = m_document.getPath();
        m_defaultScene = m_project->defaultScene;

        for(size_t i = 0; i < m_grid->getItemCount(); ++i)
        {
            ui::GridItem& tile = m_grid->getItem(i);
            const AssetFolders::Item& item = m_items[tile.getId()];
            const bool isScene = item.type == AssetFolders::ItemType::Scene;

            tile.setMarked(isScene && item.path == m_openScene);
            tile.setBadge(isScene && item.id == m_defaultScene ? "Default" : "");
        }
    }

    void ContentBrowserView::showFooter()
    {
        std::string text = std::format("{} {}", m_items.size(), m_items.size() == 1 ? "item" : "items");

        if(const ui::GridItem* selected = m_grid->getSelected())
        {
            const AssetFolders::Item& item = m_items[selected->getId()];
            text += std::format(" \xC2\xB7 Selected: {} ({})", item.name, selected->getNote());

            if(const uintmax_t size = getSizeOnDisk(item); size > 0)
                text += std::format(" \xC2\xB7 {} on disk", formatBytes(size));
        }

        m_footer->setText(std::move(text));
    }

    void ContentBrowserView::showPath()
    {
        std::vector<PathBar::Part> parts{{m_current, m_folders.get(m_current).name}};

        while(!AssetFolders::isTopFolder(parts.back().key))
        {
            const std::string parent = AssetFolders::getParent(parts.back().key);
            parts.push_back({parent, m_folders.get(parent).name});
        }

        std::ranges::reverse(parts);
        m_path->setParts(std::move(parts));

        m_back->setEnabled(m_historyIndex > 0);
        m_forward->setEnabled(m_historyIndex + 1 < m_history.size());
        m_up->setEnabled(!AssetFolders::isTopFolder(m_current));
        m_search->setPlaceholder(AssetFolders::isInScripts(m_current) ? "Search scripts..." : "Search assets...");
    }

    void ContentBrowserView::goTo(const std::string& key)
    {
        if(key != m_current)
        {
            m_history.resize(m_historyIndex + 1);
            m_history.push_back(key);
            ++m_historyIndex;
        }

        openFolder(key);
    }

    void ContentBrowserView::goThroughHistory(int step)
    {
        m_historyIndex = static_cast<size_t>(static_cast<int>(m_historyIndex) + step);
        openFolder(m_history[m_historyIndex]);
    }

    void ContentBrowserView::openFolder(const std::string& key)
    {
        m_current = key;
        m_search->setText("");
        m_grid->setSelected(nullptr);
        m_tree->setSelected(m_folderItems.at(m_current));
        showItems();
        showPath();
    }

    void ContentBrowserView::activate(const AssetFolders::Item& item)
    {
        if(item.type == AssetFolders::ItemType::Folder)
            goTo(item.key);
        else if(item.type == AssetFolders::ItemType::Scene)
            m_document.requestOpen(item.path);
        else if(item.type == AssetFolders::ItemType::Model && onModelChosen && !m_document.isLocked())
            onModelChosen(item.path);
        else if(item.type == AssetFolders::ItemType::Material && onMaterialChosen)
            onMaterialChosen(item.path);
        else if(item.type == AssetFolders::ItemType::Texture && onTextureChosen)
            onTextureChosen(item.path);
        else if(item.type == AssetFolders::ItemType::Script && onScriptChosen)
            onScriptChosen(item.path);
    }

    void ContentBrowserView::openMenu(const AssetFolders::Item& item, math::Vec2 position)
    {
        const bool isModel = item.type == AssetFolders::ItemType::Model;
        const bool changesScene = isModel || item.type == AssetFolders::ItemType::Scene;
        const bool isAvailable = !changesScene || !m_document.isLocked();

        m_menu->clear();

        ui::MenuItem& open = m_menu->addItem(isModel ? "Add to Scene" : "Open");
        open.setEnabled(isAvailable);
        open.onClicked = [this, item] { activate(item); };

        if(isModel)
        {
            ui::MenuItem& settings = m_menu->addItem("Import Settings...");
            settings.setEnabled(isAvailable);
            settings.onClicked = [this, path = item.path]
            {
                if(onImportSettingsRequested)
                    onImportSettingsRequested(path);
            };
        }

        if(item.type == AssetFolders::ItemType::Material)
        {
            const bool isChild = m_database.isChildMaterial(item.path);
            ui::MenuItem& child = m_menu->addItem("Make Child Material", isChild ? "is a child itself" : "");
            child.setEnabled(!isChild);
            child.setTooltip("A new material that follows this one. Only the values that you change in it are its own.");
            child.onClicked = [this, path = item.path]
            {
                if(onChildMaterialRequested)
                    onChildMaterialRequested(path);
            };
        }

        if(item.type == AssetFolders::ItemType::Script)
            addScriptItems(item);

        m_menu->openAt(position);
    }

    void ContentBrowserView::addScriptItems(const AssetFolders::Item& script)
    {
        if(!script.header.empty())
        {
            m_menu->addItem("Open Header").onClicked = [this, header = script.header]
            {
                if(onScriptChosen)
                    onScriptChosen(header);
            };
        }

        m_menu->addItem("Show in Explorer").onClicked = [this, path = script.path]
        {
            if(onShowInFolderRequested)
                onShowInFolderRequested(path);
        };
    }

    void ContentBrowserView::openFolderMenu(math::Vec2 position)
    {
        const bool isInScripts = AssetFolders::isInScripts(m_current);

        if(isInScripts && !m_newScript)
            return;

        m_menu->clear();

        if(isInScripts)
        {
            m_menu->addItem(*m_newScript);
        }
        else
        {
            m_menu->addItem("New Material").onClicked = [this]
            {
                if(onNewMaterialRequested)
                    onNewMaterialRequested(getCurrentFolder());
            };
        }

        m_menu->openAt(position);
    }

    bool ContentBrowserView::onRightClick(math::Vec2 position)
    {
        const math::Vec2 inEmpty = position + getRootPosition() - m_empty->getRootPosition();
        const math::Vec2 size = m_empty->getSize();
        const bool isInside = inEmpty.x >= 0.0f && inEmpty.y >= 0.0f && inEmpty.x < size.x && inEmpty.y < size.y;

        if(!m_project || !m_empty->isVisible() || !isInside)
            return false;

        openFolderMenu(position);
        return true;
    }

    std::filesystem::path ContentBrowserView::getCurrentFolder() const
    {
        return m_database.getRoot() / core::fromUtf8(m_current);
    }

    std::string ContentBrowserView::getEmptyText() const
    {
        if(!m_search->getText().empty())
            return "Nothing found";

        if(m_current == AssetFolders::k_scriptsKey)
            return "No scripts yet. Right click here to create one.";

        return m_current.empty() ? "No models, scenes or textures in the assets folder" : "This folder is empty";
    }

    std::string ContentBrowserView::getTooltip(const AssetFolders::Item& item)
    {
        if(item.type != AssetFolders::ItemType::Script)
            return item.key.substr(item.key.starts_with('/') ? 1 : 0);

        const std::string file = core::toUtf8(item.path.filename());
        return item.header.empty() ? file : file + "\n" + core::toUtf8(item.header.filename());
    }

    uintmax_t ContentBrowserView::getSizeOnDisk(const AssetFolders::Item& item)
    {
        uintmax_t total = 0;

        if(item.type == AssetFolders::ItemType::Folder)
            return total;

        for(const std::filesystem::path& file : {item.path, item.header})
        {
            std::error_code error;
            const uintmax_t size = std::filesystem::file_size(file, error);
            total += error ? 0 : size;
        }

        return total;
    }
} //namespace vlx::editor
