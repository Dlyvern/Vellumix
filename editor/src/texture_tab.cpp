#include "texture_tab.hpp"

#include "vellumix/platform/input.hpp"
#include "vellumix/ui/action.hpp"

namespace vlx::editor
{
    TextureTab::TextureTab(const TextureWindowDesc& desc, ui::DockArea& dock, ui::DockPanel& viewport) : m_desc(desc), m_dock(dock), m_viewport(viewport)
    {

    }

    void TextureTab::open(const std::filesystem::path& texture)
    {
        if(!m_panel)
            addPanel();

        if(texture != m_window->getDocument().getPath())
            m_window->open(texture);

        m_panel->setTitle(m_window->getDocument().getName());
        m_window->focusPicture();
        m_panel->open();
    }

    void TextureTab::update()
    {
        if(isVisible())
            m_window->update();
    }

    void TextureTab::endFrame(bool interacting)
    {
        if(m_window)
            m_window->getDocument().endFrame(interacting);
    }

    TextureDocument* TextureTab::getDocument() const
    {
        return m_window ? &m_window->getDocument() : nullptr;
    }

    bool TextureTab::isVisible() const
    {
        return m_panel && m_panel->isVisible();
    }

    bool TextureTab::containsFocus() const
    {
        return m_panel && m_panel->containsFocus();
    }

    void TextureTab::addPanel()
    {
        m_panel = &m_dock.addPanel("Texture", ui::DockSide::Center, m_viewport);
        m_panel->setTemporary(true);
        m_panel->addAction("Show Whole Texture", {platform::Key::Home}).onTriggered = [this] { m_window->showAll(); };
        m_panel->onClosed = [this]
        {
            m_panel->deleteLater();
            m_panel = nullptr;
            m_window = nullptr;
        };

        m_window = &m_panel->getContent().add<TextureWindow>(m_desc);
        m_window->setStretch(1.0f);
        m_window->onTextureChanged = [this]
        {
            if(onTextureChanged)
                onTextureChanged();
        };
    }
} //namespace vlx::editor
