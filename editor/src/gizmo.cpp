#include "gizmo.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <format>
#include <utility>

namespace vlx::editor
{
    namespace
    {
        constexpr float k_axisLength = 90.0f;
        constexpr float k_axisStart = 12.0f;
        constexpr float k_minAxisLength = 18.0f;
        constexpr float k_planeStart = 24.0f;
        constexpr float k_planeEnd = 42.0f;
        constexpr float k_ringRadius = 84.0f;
        constexpr float k_outerRadius = 100.0f;
        constexpr float k_centerRadius = 4.5f;
        constexpr float k_boxRadius = 5.0f;
        constexpr float k_lineWidth = 2.5f;
        constexpr float k_hitDistance = 7.0f;
        constexpr float k_edgeOn = 0.17f;

        constexpr std::array k_axisColors{ui::Color::fromHex(0xd95c55), ui::Color::fromHex(0x8cc25c), ui::Color::fromHex(0x5c8fdc)};
        constexpr std::array k_axisNames{"X", "Y", "Z"};

        float getDistance(math::Vec2 point, math::Vec2 from, math::Vec2 to)
        {
            const math::Vec2 line = to - from;
            const float square = glm::dot(line, line);
            const float along = square > 0.0f ? std::clamp(glm::dot(point - from, line) / square, 0.0f, 1.0f) : 0.0f;
            return glm::distance(point, from + line * along);
        }

        bool isInside(math::Vec2 point, const std::array<math::Vec2, 4>& corners)
        {
            int sides = 0;

            for(size_t i = 0; i < corners.size(); ++i)
            {
                const math::Vec2 edge = corners[(i + 1) % corners.size()] - corners[i];
                const math::Vec2 offset = point - corners[i];
                sides += edge.x * offset.y - edge.y * offset.x > 0.0f ? 1 : -1;
            }

            return std::abs(sides) == static_cast<int>(corners.size());
        }

        ui::Color withAlpha(ui::Color color, uint8_t alpha)
        {
            color.a = alpha;
            return color;
        }
    } //namespace

    Gizmo::Gizmo(SceneSelection& selection, history::History& history, const EditorSettings& settings) : m_selection(selection), m_history(history), m_settings(settings)
    {

    }

    void Gizmo::setCamera(const engine::Camera* camera)
    {
        m_camera = camera;
    }

    void Gizmo::setOperation(Operation operation)
    {
        release();
        m_operation = operation;
    }

    void Gizmo::setLocal(bool local)
    {
        release();
        m_local = local;
    }

    Gizmo::Operation Gizmo::getOperation() const
    {
        return m_operation;
    }

    bool Gizmo::isLocal() const
    {
        return m_local;
    }

    bool Gizmo::update(math::Vec2 position, math::Vec2 size)
    {
        if(m_drag && !m_drag->entity.isValid())
            release();

        const View view = std::exchange(m_view, makeView(position, size));
        const Shape shape = std::exchange(m_shape, makeShape());
        const bool moved = m_shape.visible && view != m_view;

        return std::exchange(m_changed, false) || moved || shape != m_shape;
    }

    void Gizmo::hover(std::optional<math::Vec2> mouse)
    {
        const Part part = mouse ? findPart(*mouse) : Part{};

        if(part == m_hovered)
            return;

        m_hovered = part;
        m_changed = true;
    }

    bool Gizmo::press(math::Vec2 mouse)
    {
        const Part part = findPart(mouse);

        if(part.handle == Handle::None)
            return false;

        const math::Vec3 axis = m_shape.axes[part.axis];

        Drag drag;
        drag.part = part;
        drag.entity = m_selection.getEntity();
        drag.start = drag.entity.transform();
        drag.parent = drag.entity.getParent().getWorldMatrix();
        drag.origin = m_shape.origin;
        drag.mouse = mouse;

        if(m_operation == Operation::Rotate)
            drag.normal = part.handle == Handle::Center ? m_shape.toCamera : axis;
        else if(part.handle == Handle::Axis)
            drag.normal = math::normalize(m_shape.toCamera - axis * math::dot(axis, m_shape.toCamera));
        else
            drag.normal = part.handle == Handle::Plane ? axis : -m_view.forward;

        drag.grab = hitPlane(mouse, drag.origin, drag.normal).value_or(drag.origin);

        m_hovered = part;
        m_drag = std::move(drag);
        m_changed = true;

        if(m_operation == Operation::Rotate)
            startRotation();

        return true;
    }

    void Gizmo::drag(math::Vec2 mouse, bool snaps)
    {
        if(!m_drag || !m_drag->entity.isValid())
            return;

        switch(m_operation)
        {
            case Operation::Move: move(mouse, snaps); break;
            case Operation::Rotate: rotate(mouse, snaps); break;
            case Operation::Scale: scale(mouse, snaps); break;
        }

        m_changed = true;
    }

    void Gizmo::release()
    {
        if(!m_drag)
            return;

        m_drag.reset();
        m_changed = true;
    }

    bool Gizmo::isDragging() const
    {
        return m_drag.has_value();
    }

    void Gizmo::draw(ui::Canvas& canvas, const ui::Font& font, const ui::Theme& theme) const
    {
        const std::optional<math::Vec2> center = m_shape.visible ? project(m_shape.origin) : std::nullopt;

        if(!center)
            return;

        switch(m_shape.operation)
        {
            case Operation::Move: drawMove(canvas, theme, *center); break;
            case Operation::Rotate: drawRotate(canvas, theme, *center); break;
            case Operation::Scale: drawScale(canvas, theme, *center); break;
        }

        if(m_drag && !m_drag->text.empty())
            drawText(canvas, font, theme, *center);
    }

    Gizmo::View Gizmo::makeView(math::Vec2 position, math::Vec2 size) const
    {
        View view;
        view.corner = position;
        view.size = size;

        if(!m_camera)
            return view;

        const math::Mat4 projection = m_camera->getProjectionMatrix();

        view.position = m_camera->getPosition();
        view.forward = m_camera->getForward();
        view.right = m_camera->getRight();
        view.up = m_camera->getUp();
        view.zoom = {projection[0][0], -projection[1][1]};
        view.nearest = m_camera->getNear();
        view.farthest = m_camera->getFar();
        view.orthographic = m_camera->getProjectionMode() == engine::Camera::ProjectionMode::Orthographic;
        return view;
    }

    Gizmo::Shape Gizmo::makeShape() const
    {
        const engine::Entity entity = m_drag ? m_drag->entity : m_selection.getEntity();

        Shape shape;
        shape.operation = m_operation;

        if(!m_camera || !entity.isValid() || m_view.size.x < 1.0f || m_view.size.y < 1.0f)
            return shape;

        if(math::determinant(math::Mat3(entity.getParent().getWorldMatrix())) == 0.0f)
            return shape;

        shape.origin = entity.getWorldPosition();

        const math::Vec3 offset = m_view.position - shape.origin;
        const float depth = -math::dot(offset, m_view.forward);

        if(!m_view.orthographic && depth < m_view.nearest)
            return shape;

        if(m_local || m_operation == Operation::Scale)
            shape.axes = math::Mat3(math::toMat4(math::normalize(entity.getWorldRotation())));

        shape.toCamera = m_view.orthographic ? -m_view.forward : math::normalize(offset);
        shape.unitsPerPoint = 2.0f * (m_view.orthographic ? 1.0f : depth) / (m_view.zoom.y * m_view.size.y);
        shape.visible = true;
        return shape;
    }

    std::optional<math::Vec2> Gizmo::project(const math::Vec3& point) const
    {
        const math::Vec3 offset = point - m_view.position;
        const float depth = math::dot(offset, m_view.forward);

        if(!m_view.orthographic && depth < m_view.nearest)
            return std::nullopt;

        const math::Vec2 side(math::dot(offset, m_view.right), -math::dot(offset, m_view.up));
        const math::Vec2 place = side * m_view.zoom / (m_view.orthographic ? 1.0f : depth);
        return m_view.corner + (place * 0.5f + 0.5f) * m_view.size;
    }

    Gizmo::Ray Gizmo::makeRay(math::Vec2 point) const
    {
        const math::Vec2 place = ((point - m_view.corner) / m_view.size * 2.0f - 1.0f) / m_view.zoom;
        const math::Vec3 side = m_view.right * place.x - m_view.up * place.y;

        if(m_view.orthographic)
            return {m_view.position + side, m_view.forward};

        return {m_view.position, math::normalize(m_view.forward + side)};
    }

    std::optional<math::Vec3> Gizmo::hitPlane(math::Vec2 mouse, const math::Vec3& point, const math::Vec3& normal) const
    {
        constexpr float k_parallel = 0.0001f;

        const Ray ray = makeRay(mouse);
        const float slope = math::dot(ray.direction, normal);

        if(std::abs(slope) < k_parallel)
            return std::nullopt;

        const float distance = math::dot(point - ray.origin, normal) / slope;

        if(distance > m_view.farthest || (!m_view.orthographic && distance <= 0.0f))
            return std::nullopt;

        return ray.origin + ray.direction * distance;
    }

    std::optional<math::Vec2> Gizmo::findTip(int axis) const
    {
        const bool isScaled = m_drag && m_operation == Operation::Scale && (m_drag->part.handle == Handle::Center || m_drag->part.axis == axis);
        const float length = k_axisLength * m_shape.unitsPerPoint * (isScaled ? m_drag->factor : 1.0f);

        const std::optional<math::Vec2> center = project(m_shape.origin);
        const std::optional<math::Vec2> tip = project(m_shape.origin + m_shape.axes[axis] * length);

        if(!center || !tip || glm::distance(*center, *tip) < k_minAxisLength)
            return std::nullopt;

        return tip;
    }

    std::optional<std::array<math::Vec2, 4>> Gizmo::findPlane(int axis) const
    {
        if(std::abs(math::dot(m_shape.axes[axis], m_shape.toCamera)) < k_edgeOn)
            return std::nullopt;

        const auto getSide = [this](int side)
        {
            const math::Vec3& direction = m_shape.axes[side % 3];
            return math::dot(direction, m_shape.toCamera) < 0.0f ? -direction : direction;
        };

        const math::Vec3 first = getSide(axis + 1) * m_shape.unitsPerPoint;
        const math::Vec3 second = getSide(axis + 2) * m_shape.unitsPerPoint;
        const std::array places{math::Vec2(k_planeStart), math::Vec2(k_planeEnd, k_planeStart), math::Vec2(k_planeEnd), math::Vec2(k_planeStart, k_planeEnd)};

        std::array<math::Vec2, 4> corners{};

        for(size_t i = 0; i < corners.size(); ++i)
        {
            const std::optional<math::Vec2> corner = project(m_shape.origin + first * places[i].x + second * places[i].y);

            if(!corner)
                return std::nullopt;

            corners[i] = *corner;
        }

        return corners;
    }

    std::vector<Gizmo::Line> Gizmo::findRing(int axis, bool whole) const
    {
        constexpr int k_lines = 64;
        constexpr float k_behind = -0.02f;

        const math::Vec3& first = m_shape.axes[(axis + 1) % 3];
        const math::Vec3& second = m_shape.axes[(axis + 2) % 3];

        const auto findPoint = [&](int index) -> std::optional<math::Vec2>
        {
            const float angle = static_cast<float>(index) * math::k_pi * 2.0f / k_lines;
            const math::Vec3 direction = first * std::cos(angle) + second * std::sin(angle);

            if(!whole && math::dot(direction, m_shape.toCamera) < k_behind)
                return std::nullopt;

            return project(m_shape.origin + direction * k_ringRadius * m_shape.unitsPerPoint);
        };

        std::vector<Line> lines;
        std::optional<math::Vec2> previous = findPoint(0);

        for(int i = 1; i <= k_lines; ++i)
        {
            const std::optional<math::Vec2> next = findPoint(i);

            if(previous && next)
                lines.push_back({*previous, *next});

            previous = next;
        }

        return lines;
    }

    std::vector<Gizmo::Line> Gizmo::findLines(int axis) const
    {
        if(m_shape.operation == Operation::Rotate)
            return findRing(axis, false);

        const std::optional<math::Vec2> center = project(m_shape.origin);
        const std::optional<math::Vec2> tip = findTip(axis);

        if(!center || !tip)
            return {};

        return {{*center + glm::normalize(*tip - *center) * k_axisStart, *tip}};
    }

    std::optional<Gizmo::Line> Gizmo::findNearest(const std::vector<Line>& lines, math::Vec2 mouse) const
    {
        const auto nearest = std::ranges::min_element(lines, {}, [mouse](const Line& line) { return getDistance(mouse, line.from, line.to); });
        return nearest == lines.end() ? std::nullopt : std::optional(*nearest);
    }

    Gizmo::Part Gizmo::findPart(math::Vec2 mouse) const
    {
        const std::optional<math::Vec2> center = m_shape.visible ? project(m_shape.origin) : std::nullopt;

        if(!center)
            return {};

        const bool isRotation = m_shape.operation == Operation::Rotate;
        const float toCenter = glm::distance(mouse, *center);

        if(!isRotation && toCenter < k_axisStart)
            return {Handle::Center};

        Part part;
        float smallest = k_hitDistance;

        for(int axis = 0; axis < 3; ++axis)
        {
            const std::optional<Line> line = findNearest(findLines(axis), mouse);
            const float distance = line ? getDistance(mouse, line->from, line->to) : k_hitDistance;

            if(distance >= smallest)
                continue;

            smallest = distance;
            part = {Handle::Axis, axis};
        }

        if(part.handle != Handle::None)
            return part;

        if(isRotation)
            return std::abs(toCenter - k_outerRadius) < k_hitDistance ? Part{Handle::Center} : Part{};

        for(int axis = 0; axis < 3 && m_shape.operation == Operation::Move; ++axis)
        {
            const std::optional<std::array<math::Vec2, 4>> corners = findPlane(axis);

            if(corners && isInside(mouse, *corners))
                return {Handle::Plane, axis};
        }

        return {};
    }

    void Gizmo::startRotation()
    {
        m_drag->lastAngle = findAngle(m_drag->mouse);
        m_drag->followsTangent = std::abs(math::dot(m_drag->normal, m_shape.toCamera)) < k_edgeOn;

        if(!m_drag->followsTangent)
            return;

        const std::optional<Line> line = findNearest(findRing(m_drag->part.axis, false), m_drag->mouse);

        if(line && line->from != line->to)
            m_drag->tangent = glm::normalize(line->to - line->from);
    }

    float Gizmo::findAngle(math::Vec2 mouse) const
    {
        const math::Vec3& normal = m_drag->normal;
        const std::optional<math::Vec3> hit = hitPlane(mouse, m_drag->origin, normal);

        if(!hit)
            return m_drag->lastAngle;

        const math::Vec3 helper = std::abs(normal.y) < 0.9f ? math::Vec3(0.0f, 1.0f, 0.0f) : math::Vec3(1.0f, 0.0f, 0.0f);
        const math::Vec3 first = math::normalize(math::cross(normal, helper));
        const math::Vec3 second = math::cross(normal, first);
        const math::Vec3 offset = *hit - m_drag->origin;

        return std::atan2(math::dot(offset, second), math::dot(offset, first));
    }

    void Gizmo::move(math::Vec2 mouse, bool snaps)
    {
        const std::optional<math::Vec3> hit = hitPlane(mouse, m_drag->origin, m_drag->normal);

        if(!hit)
            return;

        const Part part = m_drag->part;
        const float step = m_settings.translateSnap;
        math::Vec3 offset = (*hit - m_drag->grab) * m_shape.axes;

        for(int axis = 0; axis < 3; ++axis)
        {
            if((part.handle == Handle::Axis && axis != part.axis) || (part.handle == Handle::Plane && axis == part.axis))
                offset[axis] = 0.0f;
            else if(snaps && step > 0.0f)
                offset[axis] = std::round(offset[axis] / step) * step;
        }

        engine::components::Transform transform = m_drag->start;
        transform.position = math::Vec3(math::inverse(m_drag->parent) * math::Vec4(m_drag->origin + m_shape.axes * offset, 1.0f));
        m_history.set(m_drag->entity, transform, "Move");

        m_drag->text.clear();

        for(int axis = 0; axis < 3; ++axis)
        {
            if((part.handle == Handle::Axis && axis != part.axis) || (part.handle == Handle::Plane && axis == part.axis))
                continue;

            m_drag->text += std::format("{}{} {:.2f}", m_drag->text.empty() ? "" : "   ", k_axisNames[axis], offset[axis]);
        }
    }

    void Gizmo::rotate(math::Vec2 mouse, bool snaps)
    {
        if(m_drag->followsTangent)
        {
            m_drag->angle = glm::dot(mouse - m_drag->mouse, m_drag->tangent) / k_ringRadius;
        }
        else
        {
            const float angle = findAngle(mouse);
            m_drag->angle += std::remainder(angle - m_drag->lastAngle, math::k_pi * 2.0f);
            m_drag->lastAngle = angle;
        }

        const float step = math::radians(m_settings.rotateSnap);
        m_drag->shownAngle = snaps && step > 0.0f ? std::round(m_drag->angle / step) * step : m_drag->angle;

        const math::Mat4& parent = m_drag->parent;
        const math::Mat3 parentAxes(math::normalize(math::Vec3(parent[0])), math::normalize(math::Vec3(parent[1])), math::normalize(math::Vec3(parent[2])));
        const math::Mat3 turn(math::toMat4(math::angleAxis(m_drag->shownAngle, m_drag->normal)));

        engine::components::Transform transform = m_drag->start;
        transform.rotation = math::normalize(math::toQuat(math::inverse(parentAxes) * turn * parentAxes) * transform.rotation);
        m_history.set(m_drag->entity, transform, "Rotate");

        m_drag->text = std::format("{:.1f}\xC2\xB0", math::degrees(m_drag->shownAngle));
    }

    void Gizmo::scale(math::Vec2 mouse, bool snaps)
    {
        constexpr float k_smallest = 0.01f;

        const Part part = m_drag->part;
        float factor = 1.0f;

        if(part.handle == Handle::Center)
        {
            const math::Vec2 offset = mouse - m_drag->mouse;
            factor += (offset.x - offset.y) / k_axisLength;
        }
        else
        {
            const std::optional<math::Vec3> hit = hitPlane(mouse, m_drag->origin, m_drag->normal);

            if(!hit)
                return;

            factor += math::dot(*hit - m_drag->grab, m_shape.axes[part.axis]) / (k_axisLength * m_shape.unitsPerPoint);
        }

        const float step = m_settings.scaleSnap;

        if(snaps && step > 0.0f)
            factor = std::round(factor / step) * step;

        m_drag->factor = std::max(factor, k_smallest);

        engine::components::Transform transform = m_drag->start;

        for(int axis = 0; axis < 3; ++axis)
        {
            if(part.handle == Handle::Axis && axis != part.axis)
                continue;

            transform.scale[axis] = transform.scale[axis] != 0.0f ? transform.scale[axis] * m_drag->factor : m_drag->factor - 1.0f;
        }

        m_history.set(m_drag->entity, transform, "Scale");
        m_drag->text = std::format("\xC3\x97 {:.2f}", m_drag->factor);
    }

    ui::Color Gizmo::getColor(Part part, const ui::Theme& theme) const
    {
        constexpr uint8_t k_restAlpha = 80;

        const ui::Color color = part.handle == Handle::Center ? theme.text : k_axisColors[part.axis];

        if(m_drag)
            return part == m_drag->part ? theme.accent : withAlpha(color, k_restAlpha);

        return part == m_hovered ? theme.accent : color;
    }

    std::array<int, 3> Gizmo::getAxesFromBack() const
    {
        std::array<int, 3> axes{0, 1, 2};
        std::ranges::sort(axes, {}, [this](int axis) { return math::dot(m_shape.axes[axis], m_shape.toCamera); });
        return axes;
    }

    void Gizmo::drawMove(ui::Canvas& canvas, const ui::Theme& theme, math::Vec2 center) const
    {
        constexpr uint8_t k_planeAlpha = 90;
        constexpr float k_arrowLength = 14.0f;
        constexpr float k_arrowWidth = 5.5f;

        if(m_drag)
            if(const std::optional<math::Vec2> start = project(m_drag->origin))
                canvas.drawLine(*start, center, theme.textDim);

        for(int axis = 0; axis < 3; ++axis)
        {
            const std::optional<std::array<math::Vec2, 4>> corners = findPlane(axis);

            if(!corners)
                continue;

            const auto& [a, b, c, d] = *corners;
            const ui::Color color = getColor({Handle::Plane, axis}, theme);
            const ui::Color fill = withAlpha(color, std::min(color.a, k_planeAlpha));

            canvas.drawTriangle(a, b, c, fill);
            canvas.drawTriangle(a, c, d, fill);
            canvas.drawLine(a, b, color);
            canvas.drawLine(b, c, color);
            canvas.drawLine(c, d, color);
            canvas.drawLine(d, a, color);
        }

        for(const int axis : getAxesFromBack())
        {
            for(const Line& line : findLines(axis))
            {
                const math::Vec2 direction = glm::normalize(line.to - line.from);
                const math::Vec2 base = line.to - direction * k_arrowLength;
                const math::Vec2 side = math::Vec2(-direction.y, direction.x) * k_arrowWidth;
                const ui::Color color = getColor({Handle::Axis, axis}, theme);

                canvas.drawLine(line.from, base, color, k_lineWidth);
                canvas.drawTriangle(line.to, base + side, base - side, color);
            }
        }

        canvas.drawRect(center - k_centerRadius, math::Vec2(k_centerRadius * 2.0f), getColor({Handle::Center}, theme), k_centerRadius);
    }

    void Gizmo::drawRotate(ui::Canvas& canvas, const ui::Theme& theme, math::Vec2 center) const
    {
        constexpr uint8_t k_outerAlpha = 130;

        const Part outer{Handle::Center};
        const ui::Color outerColor = getColor(outer, theme);
        const bool isOuterActive = outerColor == theme.accent;

        canvas.drawBorder(center - k_outerRadius, math::Vec2(k_outerRadius * 2.0f), isOuterActive ? outerColor : withAlpha(outerColor, std::min(outerColor.a, k_outerAlpha)), 1.5f, k_outerRadius);

        for(const int axis : getAxesFromBack())
        {
            const Part part{Handle::Axis, axis};
            const ui::Color color = getColor(part, theme);

            for(const Line& line : findRing(axis, m_drag && m_drag->part == part))
                canvas.drawLine(line.from, line.to, color, k_lineWidth);
        }

        if(m_drag && !m_drag->followsTangent)
            drawAngle(canvas, theme, center);
    }

    void Gizmo::drawAngle(ui::Canvas& canvas, const ui::Theme& theme, math::Vec2 center) const
    {
        const math::Vec3 offset = m_drag->grab - m_drag->origin;

        if(math::length(offset) == 0.0f)
            return;

        const float radius = m_drag->part.handle == Handle::Center ? k_outerRadius : k_ringRadius;
        const math::Vec3 start = math::normalize(offset) * radius * m_shape.unitsPerPoint;
        const math::Vec3 current = math::angleAxis(m_drag->shownAngle, m_drag->normal) * start;

        if(const std::optional<math::Vec2> end = project(m_shape.origin + start))
            canvas.drawLine(center, *end, theme.textDim);

        if(const std::optional<math::Vec2> end = project(m_shape.origin + current))
            canvas.drawLine(center, *end, theme.accent, 1.5f);
    }

    void Gizmo::drawScale(ui::Canvas& canvas, const ui::Theme& theme, math::Vec2 center) const
    {
        const auto drawBox = [&canvas](math::Vec2 position, ui::Color color)
        {
            canvas.drawRect(position - k_boxRadius, math::Vec2(k_boxRadius * 2.0f), color, 1.5f);
        };

        for(const int axis : getAxesFromBack())
        {
            for(const Line& line : findLines(axis))
            {
                const ui::Color color = getColor({Handle::Axis, axis}, theme);
                canvas.drawLine(line.from, line.to, color, k_lineWidth);
                drawBox(line.to, color);
            }
        }

        drawBox(center, getColor({Handle::Center}, theme));
    }

    void Gizmo::drawText(ui::Canvas& canvas, const ui::Font& font, const ui::Theme& theme, math::Vec2 center) const
    {
        constexpr math::Vec2 k_padding(8.0f, 4.0f);
        constexpr float k_gap = 14.0f;

        const math::Vec2 size = font.measure(m_drag->text) + k_padding * 2.0f;
        const math::Vec2 position = glm::round(center + math::Vec2(-size.x * 0.5f, k_outerRadius + k_gap));

        canvas.drawRect(position, size, theme.popup, theme.radius);
        canvas.drawBorder(position, size, theme.popupBorder, 1.0f, theme.radius);
        canvas.drawText(font, position + k_padding, m_drag->text, theme.text);
    }
} //namespace vlx::editor
