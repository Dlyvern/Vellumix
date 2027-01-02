#include "icons.hpp"

#include "engine/components/camera.hpp"
#include "engine/components/decal.hpp"
#include "engine/components/fog.hpp"
#include "engine/components/light.hpp"
#include "engine/components/light_probes.hpp"
#include "engine/components/physics.hpp"
#include "engine/components/post_process_volume.hpp"
#include "engine/components/sky.hpp"
#include "engine/components/static_mesh.hpp"
#include "engine/components/terrain.hpp"
#include "engine/components/terrain_shape.hpp"
#include "engine/components/wind.hpp"

#include "vellumix/ui/canvas.hpp"

#include <algorithm>
#include <cmath>
#include <initializer_list>

namespace vlx::editor::icons
{
    namespace
    {
        void drawArc(ui::Canvas& canvas, math::Vec2 center, float radius, float fromDegrees, float toDegrees, ui::Color color)
        {
            constexpr int k_lines = 10;

            const auto at = [&](int line)
            {
                const float angle = math::radians(fromDegrees + (toDegrees - fromDegrees) * static_cast<float>(line) / k_lines);
                return center + math::Vec2(std::cos(angle), std::sin(angle)) * radius;
            };

            for(int line = 0; line < k_lines; ++line)
                canvas.drawLine(at(line), at(line + 1), color);
        }

        void drawArrow(ui::Canvas& canvas, math::Vec2 center, math::Vec2 direction, float size, ui::Color color)
        {
            constexpr float k_thickness = 1.5f;

            const math::Vec2 tip = center + direction * size * 0.4f;
            const math::Vec2 back = direction * size * 0.3f;
            const math::Vec2 side(-back.y, back.x);

            canvas.drawLine(center - direction * size * 0.4f, tip, color, k_thickness);
            canvas.drawLine(tip - back + side, tip, color, k_thickness);
            canvas.drawLine(tip - back - side, tip, color, k_thickness);
        }

        ui::Color fade(ui::Color color, float amount)
        {
            color.a = static_cast<uint8_t>(static_cast<float>(color.a) * amount);
            return color;
        }

        ui::Color darken(ui::Color color, float amount)
        {
            const auto scale = [amount](uint8_t channel) { return static_cast<uint8_t>(static_cast<float>(channel) * amount); };
            return {scale(color.r), scale(color.g), scale(color.b), color.a};
        }
    } //namespace

    void drawEntity(ui::Canvas& canvas, math::Vec2 center, float size, ui::Color color)
    {
        canvas.drawBorder(center - size * 0.3f, math::Vec2(size * 0.6f), color, 1.0f, size * 0.3f);
    }

    void drawGroup(ui::Canvas& canvas, math::Vec2 center, float size, ui::Color color)
    {
        const math::Vec2 half(size * 0.45f, size * 0.33f);
        const math::Vec2 tab(-size * 0.1f, -half.y);
        const math::Vec2 fold(size * 0.02f, -size * 0.19f);

        canvas.drawLine(center + math::Vec2(-half.x, half.y), center - half, color);
        canvas.drawLine(center - half, center + tab, color);
        canvas.drawLine(center + tab, center + fold, color);
        canvas.drawLine(center + fold, center + math::Vec2(half.x, fold.y), color);
        canvas.drawLine(center + math::Vec2(half.x, fold.y), center + half, color);
        canvas.drawLine(center + half, center + math::Vec2(-half.x, half.y), color);
    }

    void drawMesh(ui::Canvas& canvas, math::Vec2 center, float size, ui::Color color)
    {
        const float half = size * 0.45f;
        const math::Vec2 down(0.0f, half);
        const math::Vec2 right(half * 0.87f, half * 0.5f);
        const math::Vec2 left(-right.x, right.y);

        canvas.drawLine(center - down, center - left, color);
        canvas.drawLine(center - left, center + right, color);
        canvas.drawLine(center + right, center + down, color);
        canvas.drawLine(center + down, center + left, color);
        canvas.drawLine(center + left, center - right, color);
        canvas.drawLine(center - right, center - down, color);
        canvas.drawLine(center, center + down, color);
        canvas.drawLine(center, center - left, color);
        canvas.drawLine(center, center - right, color);
    }

    void drawCamera(ui::Canvas& canvas, math::Vec2 center, float size, ui::Color color)
    {
        const auto at = [&](float x, float y) { return center + math::Vec2(x, y) * size; };

        canvas.drawBorder(at(-0.48f, -0.26f), math::Vec2(0.62f, 0.52f) * size, color, 1.0f, size * 0.08f);
        canvas.drawLine(at(0.14f, -0.06f), at(0.46f, -0.24f), color);
        canvas.drawLine(at(0.46f, -0.24f), at(0.46f, 0.24f), color);
        canvas.drawLine(at(0.46f, 0.24f), at(0.14f, 0.06f), color);
    }

    void drawLight(ui::Canvas& canvas, math::Vec2 center, float size, ui::Color color)
    {
        constexpr int k_rays = 8;

        canvas.drawBorder(center - size * 0.2f, math::Vec2(size * 0.4f), color, 1.0f, size * 0.2f);

        for(int ray = 0; ray < k_rays; ++ray)
        {
            const float angle = static_cast<float>(ray) * math::k_pi * 2.0f / k_rays;
            const math::Vec2 direction(std::cos(angle), std::sin(angle));
            canvas.drawLine(center + direction * size * 0.34f, center + direction * size * 0.47f, color);
        }
    }

    void drawSky(ui::Canvas& canvas, math::Vec2 center, float size, ui::Color color)
    {
        const auto at = [&](float x, float y) { return center + math::Vec2(x, y) * size; };

        drawArc(canvas, at(-0.23f, 0.10f), size * 0.18f, 90.0f, 250.0f, color);
        drawArc(canvas, at(0.0f, -0.06f), size * 0.24f, 190.0f, 335.0f, color);
        drawArc(canvas, at(0.25f, 0.08f), size * 0.20f, 270.0f, 450.0f, color);
        canvas.drawLine(at(-0.23f, 0.28f), at(0.25f, 0.28f), color);
    }

    void drawLightProbes(ui::Canvas& canvas, math::Vec2 center, float size, ui::Color color)
    {
        const float radius = size * 0.09f;

        for(const float y : {-0.32f, 0.0f, 0.32f})
            for(const float x : {-0.32f, 0.0f, 0.32f})
                canvas.drawRect(center + math::Vec2(x, y) * size - radius, math::Vec2(radius * 2.0f), color, radius);
    }

    void drawFog(ui::Canvas& canvas, math::Vec2 center, float size, ui::Color color)
    {
        const auto drawStreak = [&](float from, float to, float y) { canvas.drawLine(center + math::Vec2(from, y) * size, center + math::Vec2(to, y) * size, color, 1.5f); };

        drawStreak(-0.24f, 0.34f, -0.3f);
        drawStreak(-0.44f, 0.2f, -0.1f);
        drawStreak(-0.2f, 0.44f, 0.1f);
        drawStreak(-0.36f, 0.28f, 0.3f);
    }

    void drawWind(ui::Canvas& canvas, math::Vec2 center, float size, ui::Color color)
    {
        const auto at = [&](float x, float y) { return center + math::Vec2(x, y) * size; };

        canvas.drawLine(at(-0.44f, -0.08f), at(0.08f, -0.08f), color);
        drawArc(canvas, at(0.08f, -0.24f), size * 0.16f, -180.0f, 90.0f, color);
        canvas.drawLine(at(-0.3f, 0.08f), at(0.28f, 0.08f), color);
        drawArc(canvas, at(0.28f, 0.23f), size * 0.15f, -90.0f, 160.0f, color);
        canvas.drawLine(at(-0.4f, 0.24f), at(-0.02f, 0.24f), color);
    }

    void drawTerrain(ui::Canvas& canvas, math::Vec2 center, float size, ui::Color color)
    {
        const auto at = [&](float x, float y) { return center + math::Vec2(x, y) * size; };

        canvas.drawLine(at(-0.48f, 0.3f), at(-0.14f, -0.3f), color);
        canvas.drawLine(at(-0.14f, -0.3f), at(0.2f, 0.3f), color);
        canvas.drawLine(at(0.06f, 0.05f), at(0.22f, -0.12f), color);
        canvas.drawLine(at(0.22f, -0.12f), at(0.48f, 0.3f), color);
        canvas.drawLine(at(-0.48f, 0.3f), at(0.48f, 0.3f), color);
    }

    void drawTerrainShape(ui::Canvas& canvas, math::Vec2 center, float size, ui::Color color)
    {
        const math::Vec2 middle = center + math::Vec2(0.0f, size * 0.2f);

        drawArc(canvas, middle, size * 0.3f, 180.0f, 360.0f, color);
        canvas.drawLine(middle - math::Vec2(size * 0.48f, 0.0f), middle + math::Vec2(size * 0.48f, 0.0f), color);
    }

    void drawPostProcessVolume(ui::Canvas& canvas, math::Vec2 center, float size, ui::Color color)
    {
        for(const math::Vec2 place : {math::Vec2(0.0f, -0.17f), math::Vec2(-0.17f, 0.13f), math::Vec2(0.17f, 0.13f)})
            canvas.drawBorder(center + (place - 0.26f) * size, math::Vec2(size * 0.52f), color, 1.0f, size * 0.26f);
    }

    void drawDecal(ui::Canvas& canvas, math::Vec2 center, float size, ui::Color color)
    {
        canvas.drawBorder(center - size * 0.44f, math::Vec2(size * 0.88f), color, 1.0f, size * 0.06f);
        canvas.drawRect(center - size * math::Vec2(0.24f, 0.2f), math::Vec2(size * 0.42f), color, size * 0.21f);
        canvas.drawRect(center + size * math::Vec2(0.14f, 0.12f), math::Vec2(size * 0.18f), color, size * 0.09f);
    }

    void drawLifeSpan(ui::Canvas& canvas, math::Vec2 center, float size, ui::Color color)
    {
        canvas.drawBorder(center - size * 0.44f, math::Vec2(size * 0.88f), color, 1.0f, size * 0.44f);
        canvas.drawLine(center, center - math::Vec2(0.0f, size * 0.28f), color);
        canvas.drawLine(center, center + math::Vec2(size * 0.2f, 0.0f), color);
    }

    void drawRigidBody(ui::Canvas& canvas, math::Vec2 center, float size, ui::Color color)
    {
        const math::Vec2 ground(size * 0.42f, size * 0.44f);

        canvas.drawBorder(center - size * math::Vec2(0.24f, 0.06f), math::Vec2(size * 0.48f), color, 1.0f, size * 0.24f);
        canvas.drawLine(center + math::Vec2(-ground.x, ground.y), center + ground, color);

        for(const float x : {-0.2f, 0.0f, 0.2f})
            canvas.drawLine(center + math::Vec2(x, -0.46f) * size, center + math::Vec2(x, x == 0.0f ? -0.18f : -0.24f) * size, color);
    }

    void drawCollider(ui::Canvas& canvas, math::Vec2 center, float size, ui::Color color)
    {
        const float half = size * 0.42f;
        const float arm = size * 0.24f;

        for(const float x : {-1.0f, 1.0f})
        {
            for(const float y : {-1.0f, 1.0f})
            {
                const math::Vec2 corner = center + math::Vec2(x, y) * half;
                canvas.drawLine(corner, corner - math::Vec2(x * arm, 0.0f), color);
                canvas.drawLine(corner, corner - math::Vec2(0.0f, y * arm), color);
            }
        }

        canvas.drawRect(center - size * 0.14f, math::Vec2(size * 0.28f), color, size * 0.04f);
    }

    void drawCharacter(ui::Canvas& canvas, math::Vec2 center, float size, ui::Color color)
    {
        const auto at = [&](float x, float y) { return center + math::Vec2(x, y) * size; };

        canvas.drawBorder(at(-0.13f, -0.46f), math::Vec2(size * 0.26f), color, 1.0f, size * 0.13f);
        canvas.drawLine(at(0.0f, -0.2f), at(0.0f, 0.12f), color);
        canvas.drawLine(at(-0.26f, -0.04f), at(0.26f, -0.04f), color);
        canvas.drawLine(at(0.0f, 0.12f), at(-0.2f, 0.46f), color);
        canvas.drawLine(at(0.0f, 0.12f), at(0.2f, 0.46f), color);
    }

    void drawScript(ui::Canvas& canvas, math::Vec2 center, float size, ui::Color color)
    {
        const float thickness = std::max(size * 0.07f, 1.0f);
        const auto at = [&](float x, float y) { return center + math::Vec2(x, y) * size; };

        for(const float side : {-1.0f, 1.0f})
        {
            canvas.drawLine(at(side * 0.24f, -0.26f), at(side * 0.5f, 0.0f), color, thickness);
            canvas.drawLine(at(side * 0.5f, 0.0f), at(side * 0.24f, 0.26f), color, thickness);
        }

        canvas.drawLine(at(0.1f, -0.36f), at(-0.1f, 0.36f), color, thickness);
    }

    void drawFolder(ui::Canvas& canvas, math::Vec2 center, float size, ui::Color color)
    {
        const math::Vec2 corner = center - size * math::Vec2(0.5f, 0.42f);
        const float radius = size * 0.06f;

        canvas.drawRect(corner, {size * 0.46f, size * 0.3f}, fade(color, 0.65f), radius);
        canvas.drawRect(corner + math::Vec2(0.0f, size * 0.12f), {size, size * 0.72f}, color, radius);
    }

    void drawModel(ui::Canvas& canvas, math::Vec2 center, float size, ui::Color color)
    {
        const float half = size * 0.55f;
        const math::Vec2 down(0.0f, half);
        const math::Vec2 right(half * 0.87f, half * 0.5f);
        const math::Vec2 left(-right.x, right.y);

        const auto drawFace = [&](math::Vec2 a, math::Vec2 b, math::Vec2 c, math::Vec2 d, ui::Color faceColor)
        {
            const math::Vec2 seam = (c - a) * 0.1f;

            canvas.drawTriangle(a, b, c, faceColor);
            canvas.drawTriangle(a, c, d, faceColor);
            canvas.drawLine(a + seam, c - seam, faceColor, 1.5f);
        };

        drawFace(center - right, center - down, center - left, center, color);
        drawFace(center - right, center, center + down, center + left, darken(color, 0.72f));
        drawFace(center - left, center + right, center + down, center, darken(color, 0.52f));
    }

    void drawScene(ui::Canvas& canvas, math::Vec2 center, float size, ui::Color color)
    {
        const math::Vec2 half(size * 0.6f, size * 0.46f);
        const float ground = half.y - size * 0.08f;

        canvas.drawTriangle(center + math::Vec2(-size * 0.5f, ground), center + math::Vec2(-size * 0.16f, -size * 0.12f), center + math::Vec2(size * 0.18f, ground), fade(color, 0.8f));
        canvas.drawTriangle(center + math::Vec2(size * 0.0f, ground), center + math::Vec2(size * 0.25f, size * 0.04f), center + math::Vec2(size * 0.5f, ground), fade(color, 0.5f));
        canvas.drawRect(center + math::Vec2(size * 0.2f, -size * 0.32f), math::Vec2(size * 0.2f), color, size * 0.1f);
        canvas.drawBorder(center - half, half * 2.0f, fade(color, 0.7f), size * 0.03f, size * 0.06f);
    }

    void drawTexture(ui::Canvas& canvas, math::Vec2 center, float size, ui::Color color)
    {
        constexpr int k_squares = 4;

        const float square = size * 0.92f / k_squares;
        const math::Vec2 corner = center - square * k_squares * 0.5f;

        for(int row = 0; row < k_squares; ++row)
        {
            for(int column = 0; column < k_squares; ++column)
                canvas.drawRect(corner + math::Vec2(column, row) * square, math::Vec2(square), (row + column) % 2 == 0 ? color : fade(color, 0.3f));
        }
    }

    void drawMaterial(ui::Canvas& canvas, math::Vec2 center, float size, ui::Color color)
    {
        const auto drawDisc = [&](float shift, float radius, ui::Color discColor)
        {
            canvas.drawRect(center - (shift + radius) * size, math::Vec2(radius * 2.0f * size), discColor, radius * size);
        };

        drawDisc(0.0f, 0.5f, darken(color, 0.52f));
        drawDisc(0.07f, 0.38f, darken(color, 0.76f));
        drawDisc(0.15f, 0.18f, color);
    }

    void drawPlay(ui::Canvas& canvas, math::Vec2 center, float size, ui::Color color)
    {
        const math::Vec2 half(size * 0.36f, size * 0.44f);

        canvas.drawTriangle(center - half, center + math::Vec2(size * 0.44f, 0.0f), center + math::Vec2(-half.x, half.y), color);
    }

    void drawStop(ui::Canvas& canvas, math::Vec2 center, float size, ui::Color color)
    {
        canvas.drawRect(center - size * 0.36f, math::Vec2(size * 0.72f), color, size * 0.08f);
    }

    void drawPause(ui::Canvas& canvas, math::Vec2 center, float size, ui::Color color)
    {
        const math::Vec2 bar(size * 0.24f, size * 0.8f);
        const float radius = size * 0.06f;

        canvas.drawRect(center + math::Vec2(-size * 0.36f, -size * 0.4f), bar, color, radius);
        canvas.drawRect(center + math::Vec2(size * 0.12f, -size * 0.4f), bar, color, radius);
    }

    void drawStep(ui::Canvas& canvas, math::Vec2 center, float size, ui::Color color)
    {
        const math::Vec2 half(size * 0.4f, size * 0.4f);

        canvas.drawTriangle(center - half, center + math::Vec2(size * 0.24f, 0.0f), center + math::Vec2(-half.x, half.y), color);
        canvas.drawRect(center + math::Vec2(size * 0.26f, -half.y), {size * 0.16f, half.y * 2.0f}, color, size * 0.04f);
    }

    void drawPlus(ui::Canvas& canvas, math::Vec2 center, float size, ui::Color color)
    {
        const float half = size * 0.36f;

        canvas.drawLine(center - math::Vec2(half, 0.0f), center + math::Vec2(half, 0.0f), color, 1.5f);
        canvas.drawLine(center - math::Vec2(0.0f, half), center + math::Vec2(0.0f, half), color, 1.5f);
    }

    void drawCross(ui::Canvas& canvas, math::Vec2 center, float size, ui::Color color)
    {
        const float half = size * 0.25f;

        canvas.drawLine(center - half, center + half, color, 1.5f);
        canvas.drawLine(center + math::Vec2(half, -half), center + math::Vec2(-half, half), color, 1.5f);
    }

    void drawReset(ui::Canvas& canvas, math::Vec2 center, float size, ui::Color color)
    {
        const float radius = size * 0.32f;
        const math::Vec2 tip = center - math::Vec2(0.0f, radius);

        drawArc(canvas, center, radius, -90.0f, 180.0f, color);
        canvas.drawLine(tip, tip + math::Vec2(size * 0.2f, -size * 0.18f), color);
        canvas.drawLine(tip, tip + math::Vec2(size * 0.2f, size * 0.18f), color);
    }

    void drawArrowLeft(ui::Canvas& canvas, math::Vec2 center, float size, ui::Color color)
    {
        drawArrow(canvas, center, {-1.0f, 0.0f}, size, color);
    }

    void drawArrowRight(ui::Canvas& canvas, math::Vec2 center, float size, ui::Color color)
    {
        drawArrow(canvas, center, {1.0f, 0.0f}, size, color);
    }

    void drawArrowUp(ui::Canvas& canvas, math::Vec2 center, float size, ui::Color color)
    {
        drawArrow(canvas, center, {0.0f, -1.0f}, size, color);
    }

    ui::IconFunction find(engine::Entity entity)
    {
        namespace components = engine::components;

        if(entity.get<components::Camera>())
            return drawCamera;

        if(entity.get<components::Terrain>())
            return drawTerrain;

        if(entity.get<components::StaticMesh>())
            return drawMesh;

        if(entity.get<components::DirectionalLight>() || entity.get<components::PointLight>() || entity.get<components::SpotLight>())
            return drawLight;

        if(entity.get<components::Sky>())
            return drawSky;

        if(entity.get<components::LightProbes>())
            return drawLightProbes;

        if(entity.get<components::Fog>())
            return drawFog;

        if(entity.get<components::Wind>())
            return drawWind;

        if(entity.get<components::PostProcessVolume>())
            return drawPostProcessVolume;

        if(entity.get<components::TerrainShape>())
            return drawTerrainShape;

        if(entity.get<components::Decal>())
            return drawDecal;

        if(entity.get<components::Character>())
            return drawCharacter;

        if(entity.get<components::RigidBody>())
            return drawRigidBody;

        if(entity.get<components::BoxCollider>() || entity.get<components::SphereCollider>() || entity.get<components::CapsuleCollider>())
            return drawCollider;

        return entity.getChildCount() > 0 ? drawGroup : drawEntity;
    }
} //namespace vlx::editor::icons
