#ifndef VLX_EDITOR_ICONS_HPP
#define VLX_EDITOR_ICONS_HPP

#include "engine/scene.hpp"

#include "vellumix/math/math.hpp"
#include "vellumix/ui/color.hpp"
#include "vellumix/ui/icon_function.hpp"

namespace vlx::editor::icons
{
    void drawEntity(ui::Canvas& canvas, math::Vec2 center, float size, ui::Color color);
    void drawGroup(ui::Canvas& canvas, math::Vec2 center, float size, ui::Color color);
    void drawMesh(ui::Canvas& canvas, math::Vec2 center, float size, ui::Color color);
    void drawCamera(ui::Canvas& canvas, math::Vec2 center, float size, ui::Color color);
    void drawLight(ui::Canvas& canvas, math::Vec2 center, float size, ui::Color color);
    void drawSky(ui::Canvas& canvas, math::Vec2 center, float size, ui::Color color);
    void drawLightProbes(ui::Canvas& canvas, math::Vec2 center, float size, ui::Color color);
    void drawFog(ui::Canvas& canvas, math::Vec2 center, float size, ui::Color color);
    void drawWind(ui::Canvas& canvas, math::Vec2 center, float size, ui::Color color);
    void drawTerrain(ui::Canvas& canvas, math::Vec2 center, float size, ui::Color color);
    void drawTerrainShape(ui::Canvas& canvas, math::Vec2 center, float size, ui::Color color);
    void drawPostProcessVolume(ui::Canvas& canvas, math::Vec2 center, float size, ui::Color color);
    void drawDecal(ui::Canvas& canvas, math::Vec2 center, float size, ui::Color color);
    void drawLifeSpan(ui::Canvas& canvas, math::Vec2 center, float size, ui::Color color);
    void drawRigidBody(ui::Canvas& canvas, math::Vec2 center, float size, ui::Color color);
    void drawCollider(ui::Canvas& canvas, math::Vec2 center, float size, ui::Color color);
    void drawCharacter(ui::Canvas& canvas, math::Vec2 center, float size, ui::Color color);
    void drawScript(ui::Canvas& canvas, math::Vec2 center, float size, ui::Color color);

    void drawFolder(ui::Canvas& canvas, math::Vec2 center, float size, ui::Color color);
    void drawModel(ui::Canvas& canvas, math::Vec2 center, float size, ui::Color color);
    void drawScene(ui::Canvas& canvas, math::Vec2 center, float size, ui::Color color);
    void drawTexture(ui::Canvas& canvas, math::Vec2 center, float size, ui::Color color);
    void drawMaterial(ui::Canvas& canvas, math::Vec2 center, float size, ui::Color color);

    void drawPlay(ui::Canvas& canvas, math::Vec2 center, float size, ui::Color color);
    void drawStop(ui::Canvas& canvas, math::Vec2 center, float size, ui::Color color);
    void drawPause(ui::Canvas& canvas, math::Vec2 center, float size, ui::Color color);
    void drawStep(ui::Canvas& canvas, math::Vec2 center, float size, ui::Color color);

    void drawPlus(ui::Canvas& canvas, math::Vec2 center, float size, ui::Color color);
    void drawCross(ui::Canvas& canvas, math::Vec2 center, float size, ui::Color color);
    void drawReset(ui::Canvas& canvas, math::Vec2 center, float size, ui::Color color);
    void drawArrowLeft(ui::Canvas& canvas, math::Vec2 center, float size, ui::Color color);
    void drawArrowRight(ui::Canvas& canvas, math::Vec2 center, float size, ui::Color color);
    void drawArrowUp(ui::Canvas& canvas, math::Vec2 center, float size, ui::Color color);

    ui::IconFunction find(engine::Entity entity);
} //namespace vlx::editor::icons

#endif //VLX_EDITOR_ICONS_HPP
