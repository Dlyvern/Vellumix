#include "volume_outline.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <utility>

namespace vlx::editor
{
    VolumeOutline::VolumeOutline(SceneSelection& selection) : m_selection(selection)
    {

    }

    void VolumeOutline::setCamera(const engine::Camera* camera)
    {
        m_camera = camera;
    }

    void VolumeOutline::setDraggedDecal(const std::optional<math::Mat4>& box)
    {
        m_draggedDecal = box;
    }

    bool VolumeOutline::update(math::Vec2 position, math::Vec2 size)
    {
        Shape shape;
        engine::Entity entity = m_selection.getEntity();

        if(m_camera && entity.isValid())
        {
            const Picture picture = makePicture(position, size);

            if(const auto* volume = entity.get<engine::components::PostProcessVolume>(); volume && !volume->wholeScene)
                addVolume(entity, *volume, picture, shape);

            if(const auto* decal = entity.get<engine::components::Decal>())
                addDecal(decal->getBox(entity.getWorldMatrix()), picture, shape);

            if(const auto* terrainShape = entity.get<engine::components::TerrainShape>())
                addTerrainShape(entity, *terrainShape, picture, shape);
        }

        if(m_camera && m_draggedDecal)
            addDecal(*m_draggedDecal, makePicture(position, size), shape);

        return std::exchange(m_shape, shape) != shape;
    }

    void VolumeOutline::draw(ui::Canvas& canvas, const ui::Theme& theme) const
    {
        constexpr float k_boxWidth = 2.0f;
        constexpr uint8_t k_fadeAlpha = 110;

        ui::Color fadeColor = theme.accent;
        fadeColor.a = k_fadeAlpha;

        for(const Line& line : m_shape.fade)
            canvas.drawLine(line.from, line.to, fadeColor);

        for(const Line& line : m_shape.box)
            canvas.drawLine(line.from, line.to, theme.accent, k_boxWidth);
    }

    VolumeOutline::Picture VolumeOutline::makePicture(math::Vec2 position, math::Vec2 size) const
    {
        const bool isOrthographic = m_camera->getProjectionMode() == engine::Camera::ProjectionMode::Orthographic;

        Picture picture;
        picture.projection = m_camera->getProjectionMatrix() * m_camera->getViewMatrix();
        picture.position = position;
        picture.size = size;
        picture.nearest = isOrthographic ? std::numeric_limits<float>::lowest() : m_camera->getNear();
        return picture;
    }

    void VolumeOutline::addVolume(engine::Entity entity, const engine::components::PostProcessVolume& volume, const Picture& picture, Shape& shape)
    {
        engine::PostProcessBox box = engine::PostProcessBox::make(entity, volume);
        addEdges(getMatrix(box), picture, shape.box);

        if(volume.fadeDistance <= 0.0f)
            return;

        box.halfSize += volume.fadeDistance;
        addEdges(getMatrix(box), picture, shape.fade);
    }

    void VolumeOutline::addDecal(const math::Mat4& box, const Picture& picture, Shape& shape)
    {
        constexpr float k_headLength = 0.2f;

        addEdges(box, picture, shape.box);

        const math::Vec3 center(box[3]);
        const math::Vec3 way(-box[2]);
        const float length = math::length(way);
        const math::Vec3 tip = center + way * 0.5f;
        addLine(center - way * 0.5f, tip, picture, shape.box);

        for(const int axis : {0, 1})
        {
            const math::Vec3 side(box[axis]);
            const float width = math::length(side);

            if(width <= 0.0f)
                continue;

            for(const float direction : {-0.5f, 0.5f})
                addLine(tip, tip + (side * (direction * length / width) - way) * k_headLength, picture, shape.box);
        }
    }

    void VolumeOutline::addTerrainShape(engine::Entity entity, const engine::components::TerrainShape& terrainShape, const Picture& picture, Shape& shape)
    {
        constexpr int k_lineCount = 64;
        constexpr int k_linesPerSlope = 8;

        const math::Mat4 place = terrainShape.getPlace(entity.getWorldMatrix());
        const float topRadius = 1.0f - std::clamp(terrainShape.softEdge, 0.0f, 1.0f);

        const auto findPoint = [&place](int line, float radius, float height)
        {
            const float angle = static_cast<float>(line) / k_lineCount * 2.0f * math::k_pi;
            return math::Vec3(place * math::Vec4(std::cos(angle) * radius, height, std::sin(angle) * radius, 1.0f));
        };

        for(int line = 0; line < k_lineCount; ++line)
        {
            const math::Vec3 border = findPoint(line, 1.0f, 0.0f);
            const math::Vec3 top = findPoint(line, topRadius, 1.0f);
            addLine(border, findPoint(line + 1, 1.0f, 0.0f), picture, shape.box);

            if(topRadius > 0.0f)
                addLine(top, findPoint(line + 1, topRadius, 1.0f), picture, shape.fade);

            if(line % k_linesPerSlope == 0)
                addLine(border, top, picture, shape.fade);
        }
    }

    math::Mat4 VolumeOutline::getMatrix(const engine::PostProcessBox& box)
    {
        math::Mat4 matrix(box.axes);
        matrix[3] = math::Vec4(box.center, 1.0f);
        return math::scale(matrix, box.halfSize * 2.0f);
    }

    void VolumeOutline::addEdges(const math::Mat4& box, const Picture& picture, std::vector<Line>& lines)
    {
        const auto findCorner = [&box](int index)
        {
            const math::Vec3 side((index & 1) ? 0.5f : -0.5f, (index & 2) ? 0.5f : -0.5f, (index & 4) ? 0.5f : -0.5f);
            return math::Vec3(box * math::Vec4(side, 1.0f));
        };

        for(int corner = 0; corner < 8; ++corner)
        {
            for(const int axis : {1, 2, 4})
            {
                if(!(corner & axis))
                    addLine(findCorner(corner), findCorner(corner | axis), picture, lines);
            }
        }
    }

    void VolumeOutline::addLine(const math::Vec3& start, const math::Vec3& end, const Picture& picture, std::vector<Line>& lines)
    {
        math::Vec4 from = picture.projection * math::Vec4(start, 1.0f);
        math::Vec4 to = picture.projection * math::Vec4(end, 1.0f);

        if(from.w < picture.nearest && to.w < picture.nearest)
            return;

        if(from.w < picture.nearest)
            from = glm::mix(from, to, (picture.nearest - from.w) / (to.w - from.w));
        else if(to.w < picture.nearest)
            to = glm::mix(to, from, (picture.nearest - to.w) / (from.w - to.w));

        const auto place = [&picture](const math::Vec4& corner) { return picture.position + (math::Vec2(corner) / corner.w * 0.5f + 0.5f) * picture.size; };
        lines.push_back({place(from), place(to)});
    }
} //namespace vlx::editor
