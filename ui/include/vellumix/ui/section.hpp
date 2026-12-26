#ifndef VLX_UI_SECTION_HPP
#define VLX_UI_SECTION_HPP

#include "icon_function.hpp"
#include "widget.hpp"

#include <functional>
#include <string>

namespace vlx::ui
{
    class Section : public Widget
    {
    public:
        explicit Section(std::string title);

        void setTitle(std::string title);
        void setIcon(IconFunction icon);
        void setOpen(bool open);

        Widget& getActions();
        Widget& getContent();
        const std::string& getTitle() const;
        IconFunction getIcon() const;
        bool isOpen() const;

        std::function<void(bool)> onToggled;

    private:
        class Header;

        void toggle();

        std::string m_title;
        IconFunction m_icon{nullptr};
        Header* m_header{nullptr};
        Widget* m_actions{nullptr};
        Widget* m_content{nullptr};
        bool m_open{true};
    };
} //namespace vlx::ui

#endif //VLX_UI_SECTION_HPP
