#include "vellumix/ui/action.hpp"

#include "vellumix/ui/menu.hpp"

#include <algorithm>
#include <utility>

namespace vlx::ui
{
    Action::Action(std::string text, Shortcut shortcut) : m_text(std::move(text))
    {
        addShortcut(shortcut);
    }

    Action::~Action()
    {
        for(MenuItem* item : m_items)
        {
            item->m_action = nullptr;
            item->setEnabled(false);
        }
    }

    void Action::trigger()
    {
        if(m_enabled && onTriggered)
            onTriggered();
    }

    void Action::setText(std::string text)
    {
        m_text = std::move(text);
        updateItems();
    }

    void Action::setShortcut(Shortcut shortcut)
    {
        m_shortcuts.clear();
        addShortcut(shortcut);
    }

    void Action::addShortcut(Shortcut shortcut)
    {
        if(shortcut.key != platform::Key::Unknown)
            m_shortcuts.push_back(shortcut);

        updateItems();
    }

    void Action::setEnabled(bool enabled)
    {
        m_enabled = enabled;
        updateItems();
    }

    void Action::setChecked(bool checked)
    {
        m_checked = checked;
        updateItems();
    }

    void Action::setAutoRepeat(bool autoRepeat)
    {
        m_autoRepeat = autoRepeat;
    }

    const std::string& Action::getText() const
    {
        return m_text;
    }

    const std::vector<Shortcut>& Action::getShortcuts() const
    {
        return m_shortcuts;
    }

    std::string Action::getShortcutText() const
    {
        return m_shortcuts.empty() ? std::string() : m_shortcuts.front().getText();
    }

    bool Action::hasShortcut(const Shortcut& shortcut) const
    {
        return std::ranges::find(m_shortcuts, shortcut) != m_shortcuts.end();
    }

    bool Action::isEnabled() const
    {
        return m_enabled;
    }

    bool Action::isChecked() const
    {
        return m_checked;
    }

    bool Action::isAutoRepeat() const
    {
        return m_autoRepeat;
    }

    void Action::updateItems()
    {
        for(MenuItem* item : m_items)
            item->showAction();
    }
} //namespace vlx::ui
