#ifndef VLX_EDITOR_GIZMO_HPP
#define VLX_EDITOR_GIZMO_HPP

#include "editor_settings.hpp"
#include "history/history.hpp"
#include "scene_selection.hpp"

#include "engine/camera.hpp"
#include "engine/components/transform.hpp"
#include "vellumix/math/math.hpp"
#include "vellumix/ui/canvas.hpp"
#include "vellumix/ui/font.hpp"
#include "vellumix/ui/theme.hpp"

#include <array>
#include <optional>
#include <string>
#include <vector>

namespace vlx::editor
{
    class Gizmo
    {
    public:
        enum class Operation
        {
            Move,
            Rotate,
            Scale
        };

        Gizmo(SceneSelection& selection, history::History& history, const EditorSettings& settings);

        void setCamera(const engine::Camera* camera);
        void setOperation(Operation operation);
        void setLocal(bool local);
        Operation getOperation() const;
        bool isLocal() const;

        bool update(math::Vec2 position, math::Vec2 size);
        void hover(std::optional<math::Vec2> mouse);
        bool press(math::Vec2 mouse);
        void drag(math::Vec2 mouse, bool snaps);
        void release();
        bool isDragging() const;

        void draw(ui::Canvas& canvas, const ui::Font& font, const ui::Theme& theme) const;

    private:
        enum class Handle
        {
            None,
            Axis,
            Plane,
            Center
        };

        struct Part
        {
            Handle handle{Handle::None};
            int axis{0};

            bool operator==(const Part&) const = default;
        };

        struct View
        {
            math::Vec3 position{0.0f};
            math::Vec3 forward{0.0f};
            math::Vec3 right{0.0f};
            math::Vec3 up{0.0f};
            math::Vec2 zoom{1.0f};
            math::Vec2 corner{0.0f};
            math::Vec2 size{0.0f};
            float nearest{0.0f};
            float farthest{0.0f};
            bool orthographic{false};

            bool operator==(const View&) const = default;
        };

        struct Shape
        {
            math::Vec3 origin{0.0f};
            math::Mat3 axes{1.0f};
            math::Vec3 toCamera{0.0f};
            float unitsPerPoint{0.0f};
            Operation operation{Operation::Move};
            bool visible{false};

            bool operator==(const Shape&) const = default;
        };

        struct Drag
        {
            Part part;
            engine::Entity entity;
            engine::components::Transform start;
            math::Mat4 parent{1.0f};
            math::Vec3 origin{0.0f};
            math::Vec3 normal{0.0f};
            math::Vec3 grab{0.0f};
            math::Vec2 mouse{0.0f};
            math::Vec2 tangent{0.0f};
            float lastAngle{0.0f};
            float angle{0.0f};
            float shownAngle{0.0f};
            float factor{1.0f};
            bool followsTangent{false};
            std::string text;
        };

        struct Line
        {
            math::Vec2 from{0.0f};
            math::Vec2 to{0.0f};
        };

        struct Ray
        {
            math::Vec3 origin{0.0f};
            math::Vec3 direction{0.0f};
        };

        View makeView(math::Vec2 position, math::Vec2 size) const;
        Shape makeShape() const;

        std::optional<math::Vec2> project(const math::Vec3& point) const;
        Ray makeRay(math::Vec2 point) const;
        std::optional<math::Vec3> hitPlane(math::Vec2 mouse, const math::Vec3& point, const math::Vec3& normal) const;

        std::optional<math::Vec2> findTip(int axis) const;
        std::optional<std::array<math::Vec2, 4>> findPlane(int axis) const;
        std::vector<Line> findRing(int axis, bool whole) const;
        std::optional<Line> findNearest(const std::vector<Line>& lines, math::Vec2 mouse) const;
        std::vector<Line> findLines(int axis) const;
        Part findPart(math::Vec2 mouse) const;

        void startRotation();
        float findAngle(math::Vec2 mouse) const;

        void move(math::Vec2 mouse, bool snaps);
        void rotate(math::Vec2 mouse, bool snaps);
        void scale(math::Vec2 mouse, bool snaps);

        ui::Color getColor(Part part, const ui::Theme& theme) const;
        std::array<int, 3> getAxesFromBack() const;
        void drawMove(ui::Canvas& canvas, const ui::Theme& theme, math::Vec2 center) const;
        void drawRotate(ui::Canvas& canvas, const ui::Theme& theme, math::Vec2 center) const;
        void drawScale(ui::Canvas& canvas, const ui::Theme& theme, math::Vec2 center) const;
        void drawAngle(ui::Canvas& canvas, const ui::Theme& theme, math::Vec2 center) const;
        void drawText(ui::Canvas& canvas, const ui::Font& font, const ui::Theme& theme, math::Vec2 center) const;

        SceneSelection& m_selection;
        history::History& m_history;
        const EditorSettings& m_settings;
        const engine::Camera* m_camera{nullptr};

        Operation m_operation{Operation::Move};
        bool m_local{false};

        View m_view;
        Shape m_shape;
        Part m_hovered;
        std::optional<Drag> m_drag;
        bool m_changed{false};
    };
} //namespace vlx::editor

#endif //VLX_EDITOR_GIZMO_HPP
