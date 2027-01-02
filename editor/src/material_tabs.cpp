#include "material_tabs.hpp"

#include "vellumix/platform/input.hpp"
#include "vellumix/ui/action.hpp"

#include <algorithm>
#include <format>
#include <utility>

namespace vlx::editor
{
    MaterialTabs::MaterialTabs(const MaterialTabsDesc& desc) : m_desc(desc)
    {
        addDialogs();
    }

    void MaterialTabs::addDialogs()
    {
        m_changes = &m_desc.root.add<ui::Dialog>("Save changes?");
        m_changes->onCancelled = [this]
        {
            m_changes->close();
            m_asked.clear();
            m_onAnswered = nullptr;
        };

        m_changes->addButton("Cancel").onClicked = m_changes->onCancelled;
        m_changes->addButton("Don't Save").onClicked = [this] { answer(); };
        m_changes->addButton("Save").onClicked = [this] { saveAsked(); };

        m_message = &m_desc.root.add<ui::Dialog>("Vellumix");
        m_message->onCancelled = [this] { m_message->close(); };
        m_message->addButton("OK").onClicked = m_message->onCancelled;

        m_turnNormal = &m_desc.root.add<ui::Dialog>("Back to normal material?");
        m_turnNormal->onCancelled = [this] { m_turnNormal->close(); };
        m_turnNormal->addButton("Cancel").onClicked = m_turnNormal->onCancelled;
        m_turnNormalButton = &m_turnNormal->addButton("Back to Normal");
    }

    void MaterialTabs::askToTurnNormal(MaterialView& view)
    {
        m_turnNormal->setText(std::format("All boxes and lines of {} go away. The material looks like it did before you turned it into a custom shader. Ctrl+Z brings the boxes back.", view.getDocument().getName()));
        m_turnNormalButton->onClicked = [this, &view]
        {
            m_turnNormal->close();
            view.turnIntoNormal();
        };

        m_turnNormal->open();
    }

    void MaterialTabs::open(const std::filesystem::path& material)
    {
        const auto opened = std::ranges::find_if(m_tabs, [&material](const Tab& tab) { return tab.view->getDocument().getPath() == material; });

        if(opened != m_tabs.end())
        {
            opened->view->refresh();
            show(*opened);
            return;
        }

        if(m_tabs.empty() || m_tabs.back().view->getDocument().hasChanges())
            addTab();

        m_tabs.back().view->open(material);
        show(m_tabs.back());
    }

    void MaterialTabs::saveActive()
    {
        if(!m_active)
            return;

        finishEditing();
        save(*m_tabs.back().view);
    }

    void MaterialTabs::finishEditing()
    {
        for(const Tab& tab : m_tabs)
            tab.view->finishEditing();
    }

    void MaterialTabs::reloadTextures()
    {
        for(const Tab& tab : m_tabs)
            tab.view->reloadTextures();
    }

    void MaterialTabs::askToSave(std::function<void()> onAnswered)
    {
        std::vector<MaterialView*> changed;

        for(const Tab& tab : m_tabs)
        {
            if(tab.view->getDocument().hasChanges())
                changed.push_back(tab.view);
        }

        ask(std::move(changed), std::move(onAnswered));
    }

    void MaterialTabs::update(bool interacting)
    {
        updateCurrent();

        for(const Tab& tab : m_tabs)
        {
            tab.panel->setTitle(getTitle(tab));

            if(tab.panel->isVisible())
                tab.view->update(interacting);
        }

        updateRenderer();
    }

    void MaterialTabs::endFrame(bool interacting)
    {
        for(const Tab& tab : m_tabs)
            tab.view->getDocument().endFrame(interacting);
    }

    void MaterialTabs::renderPreviews(gpu::CommandList& commands)
    {
        for(const Tab& tab : m_tabs)
        {
            if(m_previewRenderer && tab.panel->isVisible())
                tab.view->renderPreview(commands, *m_previewRenderer);
        }
    }

    MaterialDocument* MaterialTabs::getActive() const
    {
        return m_active ? &m_tabs.back().view->getDocument() : nullptr;
    }

    bool MaterialTabs::isVisible() const
    {
        return std::ranges::any_of(m_tabs, [](const Tab& tab) { return tab.panel->isVisible(); });
    }

    bool MaterialTabs::isAsking() const
    {
        return m_changes->isOpen() || m_message->isOpen() || m_turnNormal->isOpen();
    }

    void MaterialTabs::addTab()
    {
        ui::DockPanel& panel = m_desc.dock.addPanel("Material", ui::DockSide::Center, m_desc.viewport);
        panel.setTemporary(true);
        panel.canClose = [this, &panel] { return requestClose(panel); };
        panel.onClosed = [this, &panel] { remove(panel); };

        MaterialView& view = panel.getContent().add<MaterialView>(m_desc.preview, m_desc.pictures, m_desc.compiler);
        view.setStretch(1.0f);
        view.onNormalRequested = [this, &view] { askToTurnNormal(view); };
        view.onParentRequested = [this](const std::filesystem::path& parent) { open(parent); };
        panel.addAction("Show All Nodes", {platform::Key::Home}).onTriggered = [&view] { view.showAllNodes(); };
        view.onSaveRequested = [this, &view]
        {
            view.finishEditing();
            save(view);
        };

        m_tabs.push_back({&panel, &view});
    }

    void MaterialTabs::show(const Tab& tab)
    {
        tab.panel->setTitle(getTitle(tab));
        tab.view->focusNodes();
        tab.panel->open();
    }

    void MaterialTabs::remove(ui::DockPanel& panel)
    {
        std::erase_if(m_tabs, [&panel](const Tab& tab) { return tab.panel == &panel; });
        m_active = false;
        panel.deleteLater();
    }

    bool MaterialTabs::requestClose(ui::DockPanel& panel)
    {
        MaterialView& view = *std::ranges::find(m_tabs, &panel, &Tab::panel)->view;
        view.finishEditing();

        if(!view.getDocument().hasChanges())
            return true;

        ask({&view}, [this, &panel]
        {
            panel.close();
            remove(panel);
        });

        return false;
    }

    void MaterialTabs::ask(std::vector<MaterialView*> views, std::function<void()> onAnswered)
    {
        constexpr size_t k_maxNames = 5;

        m_asked = std::move(views);
        m_onAnswered = std::move(onAnswered);

        if(m_asked.empty())
        {
            answer();
            return;
        }

        std::string names;

        for(size_t index = 0; index < std::min(m_asked.size(), k_maxNames); ++index)
            names += (index > 0 ? ", " : "") + m_asked[index]->getDocument().getName();

        if(m_asked.size() > k_maxNames)
            names += std::format(" and {} more", m_asked.size() - k_maxNames);

        m_changes->setText(m_asked.size() == 1 ? std::format("The material {} has changes that are not saved.", names) : std::format("{} materials have changes that are not saved: {}.", m_asked.size(), names));
        m_changes->open();
    }

    void MaterialTabs::saveAsked()
    {
        for(MaterialView* view : m_asked)
        {
            if(!save(*view))
            {
                m_changes->onCancelled();
                return;
            }
        }

        answer();
    }

    void MaterialTabs::answer()
    {
        m_changes->close();
        m_asked.clear();

        if(const std::function<void()> onAnswered = std::exchange(m_onAnswered, nullptr))
            onAnswered();
    }

    bool MaterialTabs::save(MaterialView& view)
    {
        MaterialDocument& document = view.getDocument();

        if(!document.hasChanges())
            return true;

        view.compile();

        if(!document.save())
        {
            m_message->setText(std::format("The material {} could not be saved. The log says why.", document.getName()));
            m_message->open();
            return false;
        }

        m_desc.sceneShaders.showSaved(document.getPath());
        refreshChildren(document.getPath());

        if(onSaved)
            onSaved();

        return true;
    }

    void MaterialTabs::refreshChildren(const std::filesystem::path& parent)
    {
        for(const Tab& tab : m_tabs)
        {
            if(m_desc.preview.database.getMaterialPath(tab.view->getDocument().getPath()).parent == parent)
                tab.view->refresh();
        }
    }

    void MaterialTabs::updateCurrent()
    {
        auto current = std::ranges::find_if(m_tabs, [](const Tab& tab) { return tab.panel->containsFocus(); });

        if(current == m_tabs.end() && !m_tabs.empty() && !m_tabs.back().panel->isVisible())
            current = std::ranges::find_if(m_tabs, [](const Tab& tab) { return tab.panel->isVisible(); });

        if(current != m_tabs.end())
            std::rotate(current, current + 1, m_tabs.end());

        if(m_tabs.empty() || !m_tabs.back().panel->isVisible())
            m_active = false;
        else if(!m_desc.viewport.isVisible() || m_tabs.back().panel->containsFocus())
            m_active = true;
        else if(m_desc.dock.containsFocus())
            m_active = false;
    }

    void MaterialTabs::updateRenderer()
    {
        const bool hasPreview = std::ranges::any_of(m_tabs, [](const Tab& tab) { return tab.view->isPreviewRunning(); });

        if(hasPreview == m_hasPreview)
            return;

        m_hasPreview = hasPreview;
        m_previewRenderer = hasPreview ? engine::MaterialPreviewRenderer::create(m_desc.preview.device) : nullptr;
    }

    std::string MaterialTabs::getTitle(const Tab& tab)
    {
        const MaterialDocument& document = tab.view->getDocument();
        return document.getName() + (document.hasChanges() ? "*" : "");
    }
} //namespace vlx::editor
