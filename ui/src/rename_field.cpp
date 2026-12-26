#include "rename_field.hpp"

#include "vellumix/ui/key_event.hpp"

#include <cstddef>
#include <utility>

namespace vlx::ui
{
    RenameField::RenameField()
    {
        setPadding(k_padding);
        setVisible(false);
    }

    void RenameField::start(const std::string& text)
    {
        setText(text);
        m_original = getText();
        setVisible(true);
        selectAll();
        requestFocus();
    }

    std::optional<std::string> RenameField::finish()
    {
        setVisible(false);

        const std::string& text = getText();
        const size_t first = text.find_first_not_of(' ');

        if(first == std::string::npos || text == m_original)
            return std::nullopt;

        std::string name = text.substr(first, text.find_last_not_of(' ') - first + 1);
        return name == m_original ? std::nullopt : std::optional(std::move(name));
    }

    bool RenameField::onRightClick(math::Vec2 position)
    {
        return true;
    }

    void RenameField::onFocusLost()
    {
        TextField::onFocusLost();

        if(onFinished)
            onFinished(true);
    }

    bool RenameField::onKeyPress(const KeyEvent& event)
    {
        using platform::Key;

        switch(event.key)
        {
            case Key::Enter:
            case Key::NumpadEnter:
            case Key::Tab:
            case Key::Escape:
                if(!event.repeated && onFinished)
                    onFinished(event.key != Key::Escape);

                return true;

            default:
                return TextField::onKeyPress(event) || !event.control;
        }
    }
} //namespace vlx::ui
