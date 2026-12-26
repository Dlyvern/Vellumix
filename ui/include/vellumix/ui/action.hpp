#ifndef VLX_UI_ACTION_HPP
#define VLX_UI_ACTION_HPP

#include "shortcut.hpp"

#include "vellumix/platform/input.hpp"

#include <functional>
#include <string>
#include <vector>

namespace vlx::ui
{
    class MenuItem;

    class Action
    {
    public:
        explicit Action(std::string text, Shortcut shortcut = {});
        ~Action();
        Action(const Action&) = delete;
        Action& operator=(const Action&) = delete;

        void trigger();

        void setText(std::string text);
        void setShortcut(Shortcut shortcut);
        void addShortcut(Shortcut shortcut);
        void setEnabled(bool enabled);
        void setChecked(bool checked);
        void setAutoRepeat(bool autoRepeat);

        const std::string& getText() const;
        const std::vector<Shortcut>& getShortcuts() const;
        std::string getShortcutText() const;
        bool hasShortcut(const Shortcut& shortcut) const;
        bool isEnabled() const;
        bool isChecked() const;
        bool isAutoRepeat() const;

        std::function<void()> onTriggered;

    private:
        friend class MenuItem;

        void updateItems();

        std::string m_text;
        std::vector<Shortcut> m_shortcuts;
        std::vector<MenuItem*> m_items;
        bool m_enabled{true};
        bool m_checked{false};
        bool m_autoRepeat{false};
    };
} //namespace vlx::ui

#endif //VLX_UI_ACTION_HPP
