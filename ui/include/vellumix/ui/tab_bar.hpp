#ifndef VLX_UI_TAB_BAR_HPP
#define VLX_UI_TAB_BAR_HPP

#include "widget.hpp"

#include <cstddef>
#include <functional>
#include <optional>
#include <string>
#include <vector>

namespace vlx::ui
{
    class TabBar : public Widget
    {
    public:
        void addTab(std::string text);
        void setSelected(size_t index);

        size_t getSelected() const;
        size_t getTabCount() const;

        std::function<void(size_t)> onSelected;

    protected:
        math::Vec2 measure() const override;
        void onDraw(Canvas& canvas) override;
        void onMouseMove(math::Vec2 position) override;
        void onMouseLeave() override;
        void onMousePress(math::Vec2 position) override;

    private:
        float getTabWidth(const std::string& text) const;
        std::optional<size_t> findTab(math::Vec2 position) const;
        void setHovered(std::optional<size_t> index);

        std::vector<std::string> m_tabs;
        std::optional<size_t> m_hovered;
        size_t m_selected{0};
    };
} //namespace vlx::ui

#endif //VLX_UI_TAB_BAR_HPP
