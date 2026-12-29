#ifndef VLX_UI_SCROLL_AREA_HPP
#define VLX_UI_SCROLL_AREA_HPP

#include "widget.hpp"

namespace vlx::ui
{
    class ScrollArea : public Widget
    {
    public:
        ScrollArea();

        void setScroll(float scroll);

        Widget& getContent();
        float getScroll() const;
        float getMaxScroll() const;

    protected:
        math::Vec2 measure() const override;
        void onLayout() override;
        bool clipsChildren() const override;
        bool onScroll(math::Vec2 position, float delta) override;
        void onReveal(math::Vec2 position, math::Vec2 size) override;
        bool onDragScroll(math::Vec2 position) override;

    private:
        class Bar;

        Widget* m_content{nullptr};
        Bar* m_bar{nullptr};
        float m_scroll{0.0f};
        float m_maxScroll{0.0f};
    };
} //namespace vlx::ui

#endif //VLX_UI_SCROLL_AREA_HPP
