#ifndef VLX_EDITOR_PATH_BAR_HPP
#define VLX_EDITOR_PATH_BAR_HPP

#include "vellumix/math/math.hpp"
#include "vellumix/ui/widget.hpp"

#include <cstddef>
#include <functional>
#include <optional>
#include <string>
#include <vector>

namespace vlx::editor
{
    class PathBar : public ui::Widget
    {
    public:
        struct Part
        {
            std::string key;
            std::string name;
        };

        void setParts(std::vector<Part> parts);

        std::function<void(const std::string& key)> onClicked;

    protected:
        math::Vec2 measure() const override;
        void onDraw(ui::Canvas& canvas) override;
        void onMouseMove(math::Vec2 position) override;
        void onMouseLeave() override;
        void onMousePress(math::Vec2 position) override;
        void onMouseRelease(bool inside) override;

    private:
        struct Place
        {
            size_t index{0};
            float left{0.0f};
            float width{0.0f};
        };

        std::vector<Place> getPlaces() const;
        std::optional<size_t> findPart(math::Vec2 position) const;

        std::vector<Part> m_parts;
        std::optional<size_t> m_hovered;
        std::optional<size_t> m_pressed;
    };
} //namespace vlx::editor

#endif //VLX_EDITOR_PATH_BAR_HPP
