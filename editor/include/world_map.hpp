#ifndef VLX_EDITOR_WORLD_MAP_HPP
#define VLX_EDITOR_WORLD_MAP_HPP

#include "world_picture.hpp"

#include "engine/cell_info.hpp"
#include "engine/cell_place.hpp"

#include "vellumix/math/math.hpp"
#include "vellumix/ui/canvas.hpp"
#include "vellumix/ui/widget.hpp"

#include <functional>
#include <map>
#include <optional>
#include <set>

namespace vlx::editor
{
    class WorldMap : public ui::Widget
    {
    public:
        using Cells = std::map<engine::CellPlace, engine::CellState>;

        void setCells(Cells cells);
        void setPicture(WorldPicture picture);
        void setCamera(const math::Vec3& position, const math::Vec3& forward);
        void showAll();

        const std::set<engine::CellPlace>& getSelected() const;
        math::Vec2 toWorld(math::Vec2 point) const;
        math::Vec2 toPoint(math::Vec2 world) const;

        std::function<void()> onSelectionChanged;
        std::function<void(math::Vec2 world)> onVisited;

    protected:
        void onLayout() override;
        void onDraw(ui::Canvas& canvas) override;
        bool onScroll(math::Vec2 position, float delta) override;
        void onMousePress(math::Vec2 position) override;
        void onMouseMove(math::Vec2 position) override;
        void onMouseRelease(bool inside) override;
        void onMouseLeave() override;
        void onDoubleClick(math::Vec2 position) override;
        bool onMiddlePress(math::Vec2 position) override;
        void onMiddleMove(math::Vec2 position) override;
        void onMiddleRelease() override;

    private:
        struct Area
        {
            math::Vec2 min{0.0f};
            math::Vec2 max{0.0f};
        };

        struct Drag
        {
            math::Vec2 start{0.0f};
            math::Vec2 end{0.0f};
            bool adds{false};
        };

        Area findWorldArea() const;
        std::set<engine::CellPlace> findCells(const Drag& drag) const;
        std::set<engine::CellPlace> findSelected(const Drag& drag) const;
        void select(std::set<engine::CellPlace> places);
        void lookAt(math::Vec2 world, math::Vec2 point);

        void drawCells(ui::Canvas& canvas, const std::set<engine::CellPlace>& selected) const;
        void drawCamera(ui::Canvas& canvas) const;
        void drawArea(ui::Canvas& canvas, math::Vec2 from, math::Vec2 to) const;

        static ui::Color fade(ui::Color color, float share);

        Cells m_cells;
        WorldPicture m_picture;
        std::set<engine::CellPlace> m_selected;

        math::Vec2 m_cameraPosition{0.0f};
        math::Vec2 m_cameraForward{0.0f, -1.0f};

        math::Vec2 m_center{0.0f};
        float m_zoom{1.0f};
        bool m_isFitted{true};

        std::optional<engine::CellPlace> m_hovered;
        std::optional<Drag> m_drag;
        std::optional<math::Vec2> m_grab;
    };
} //namespace vlx::editor

#endif //VLX_EDITOR_WORLD_MAP_HPP
