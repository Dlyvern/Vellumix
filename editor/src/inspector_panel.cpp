#include "inspector_panel.hpp"

#include "engine/components/light.hpp"
#include "engine/components/name.hpp"
#include "engine/components/sky.hpp"
#include "engine/components/static_mesh.hpp"

#include "imgui.h"
#include "imgui_stdlib.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <string_view>

namespace vlx::editor
{
    namespace
    {
        constexpr float k_labelWidth = 72.0f;
        constexpr float k_previewSize = 64.0f;

        bool sameEntity(engine::Entity a, engine::Entity b)
        {
            return a.getScene() == b.getScene() && a.getId() == b.getId();
        }

        const char* meshName(const engine::Mesh* mesh)
        {
            if(!mesh)
                return "None";

            return mesh->name.empty() ? "(unnamed)" : mesh->name.c_str();
        }

        bool containsIgnoreCase(std::string_view text, std::string_view pattern)
        {
            if(pattern.empty())
                return true;

            auto it = std::search(text.begin(), text.end(), pattern.begin(), pattern.end(), [](char a, char b)
            {
                return std::tolower(static_cast<unsigned char>(a)) == std::tolower(static_cast<unsigned char>(b));
            });

            return it != text.end();
        }

        bool beginPropertyTable(const char* id)
        {
            if(!ImGui::BeginTable(id, 2, ImGuiTableFlags_SizingStretchProp))
                return false;

            ImGui::TableSetupColumn("Label", ImGuiTableColumnFlags_WidthFixed, k_labelWidth);
            ImGui::TableSetupColumn("Value", ImGuiTableColumnFlags_WidthStretch);
            return true;
        }

        void propertyLabel(const char* label)
        {
            ImGui::TableNextRow();
            ImGui::TableSetColumnIndex(0);
            ImGui::AlignTextToFramePadding();
            ImGui::TextDisabled("%s", label);
            ImGui::TableSetColumnIndex(1);
        }

        bool vec3Row(const char* label, math::Vec3& value, float speed, const math::Vec3& resetValue, const char* format, bool& reset)
        {
            reset = false;
            bool changed = false;

            ImGui::PushID(label);
            propertyLabel(label);

            const float resetWidth = ImGui::GetFrameHeight();
            ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x - resetWidth - ImGui::GetStyle().ItemSpacing.x);
            changed |= ImGui::DragFloat3("##value", &value.x, speed, 0.0f, 0.0f, format);

            ImGui::SameLine();

            if(ImGui::Button("R", ImVec2(resetWidth, 0.0f)))
            {
                value = resetValue;
                reset = true;
                changed = true;
            }

            if(ImGui::IsItemHovered())
                ImGui::SetTooltip("Reset %s", label);

            ImGui::PopID();
            return changed;
        }

        float linearToSrgb(float value)
        {
            return value <= 0.0031308f ? value * 12.92f : 1.055f * std::pow(value, 1.0f / 2.4f) - 0.055f;
        }

        float srgbToLinear(float value)
        {
            return value <= 0.04045f ? value / 12.92f : std::pow((value + 0.055f) / 1.055f, 2.4f);
        }

        void colorRow(const char* label, math::Vec3& linear)
        {
            ImGui::PushID(label);
            propertyLabel(label);

            float srgb[3]{linearToSrgb(linear.x), linearToSrgb(linear.y), linearToSrgb(linear.z)};

            ImGui::SetNextItemWidth(-FLT_MIN);

            if(ImGui::ColorEdit3("##value", srgb, ImGuiColorEditFlags_Float))
                linear = math::Vec3(srgbToLinear(srgb[0]), srgbToLinear(srgb[1]), srgbToLinear(srgb[2]));

            ImGui::PopID();
        }

        bool floatRow(const char* label, float& value, float speed, float min, float max, const char* format)
        {
            ImGui::PushID(label);
            propertyLabel(label);

            ImGui::SetNextItemWidth(-FLT_MIN);
            const bool changed = ImGui::DragFloat("##value", &value, speed, min, max, format, ImGuiSliderFlags_AlwaysClamp);

            ImGui::PopID();
            return changed;
        }

        void checkboxRow(const char* label, bool& value)
        {
            ImGui::PushID(label);
            propertyLabel(label);
            ImGui::Checkbox("##value", &value);
            ImGui::PopID();
        }

        void coneRows(float& innerAngle, float& outerAngle)
        {
            float inner = math::degrees(innerAngle);
            float outer = math::degrees(outerAngle);

            if(floatRow("Inner", inner, 0.2f, 0.0f, 89.0f, "%.1f\xC2\xB0"))
                innerAngle = math::radians(std::min(inner, outer));

            if(floatRow("Outer", outer, 0.2f, 0.0f, 89.0f, "%.1f\xC2\xB0"))
                outerAngle = math::radians(std::max(outer, inner));
        }

        bool sceneHasDirectionalLight(engine::Entity entity)
        {
            bool found = false;

            entity.getScene()->each<engine::components::DirectionalLight>([&found](engine::Entity, engine::components::DirectionalLight&)
            {
                found = true;
            });

            return found;
        }

        bool sceneHasSky(engine::Entity entity)
        {
            bool found = false;

            entity.getScene()->each<engine::components::Sky>([&found](engine::Entity, engine::components::Sky&)
            {
                found = true;
            });

            return found;
        }
    } //namespace

    InspectorPanel::InspectorPanel(engine::AssetStore& assets, history::History& history) : m_assets(assets), m_history(history)
    {

    }

    void InspectorPanel::draw(bool* open, engine::Entity selected)
    {
        if(!ImGui::Begin("Inspector", open))
        {
            ImGui::End();
            return;
        }

        if(!selected.isValid())
        {
            ImGui::TextDisabled("No entity selected");
            ImGui::End();
            return;
        }

        drawHeader(selected);
        drawTransform(selected);
        drawStaticMesh(selected);
        drawDirectionalLight(selected);
        drawPointLight(selected);
        drawSpotLight(selected);
        drawSky(selected);
        drawAddComponent(selected);

        ImGui::End();
    }

    void InspectorPanel::drawHeader(engine::Entity entity)
    {
        char idLabel[32];
        std::snprintf(idLabel, sizeof(idLabel), "#%u", entity.getId().index);

        const float idWidth = ImGui::CalcTextSize(idLabel).x;
        engine::components::Name* name = entity.get<engine::components::Name>();

        if(name)
        {
            ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x - idWidth - ImGui::GetStyle().ItemSpacing.x);
            ImGui::InputTextWithHint("##name", "Name", &name->value);
        }
        else if(ImGui::Button("Add name", ImVec2(ImGui::GetContentRegionAvail().x - idWidth - ImGui::GetStyle().ItemSpacing.x, 0.0f)))
        {
            entity.add<engine::components::Name>(engine::components::Name{"Entity"});
        }

        ImGui::SameLine();
        ImGui::AlignTextToFramePadding();
        ImGui::TextDisabled("%s", idLabel);

        ImGui::Spacing();
    }

    void InspectorPanel::syncRotation(engine::Entity entity)
    {
        const math::Quat rotation = entity.transform().rotation;

        if(sameEntity(entity, m_rotationEntity) && rotation == m_rotationSource)
            return;

        const math::Vec3 radians = math::eulerAngles(rotation);

        m_rotationEntity = entity;
        m_rotationSource = rotation;
        m_rotationDegrees = math::Vec3(math::degrees(radians.x), math::degrees(radians.y), math::degrees(radians.z)) + math::Vec3(0.0f);
    }

    void InspectorPanel::drawTransform(engine::Entity entity)
    {
        if(!ImGui::CollapsingHeader("Transform", ImGuiTreeNodeFlags_DefaultOpen))
            return;

        syncRotation(entity);

        engine::components::Transform transform = entity.transform();

        if(!beginPropertyTable("##transform"))
            return;

        bool reset = false;
        bool changed = false;

        changed |= vec3Row("Position", transform.position, 0.05f, math::Vec3(0.0f), "%.3f", reset);

        if(vec3Row("Rotation", m_rotationDegrees, 0.5f, math::Vec3(0.0f), "%.1f\xC2\xB0", reset))
        {
            const math::Vec3 radians(math::radians(m_rotationDegrees.x), math::radians(m_rotationDegrees.y), math::radians(m_rotationDegrees.z));
            transform.rotation = math::fromEuler(radians);
            m_rotationSource = transform.rotation;
            changed = true;
        }

        const math::Vec3 oldScale = transform.scale;
        math::Vec3 scale = oldScale;

        if(vec3Row("Scale", scale, 0.01f, math::Vec3(1.0f), "%.3f", reset))
        {
            if(m_uniformScale && !reset)
            {
                const int axis = scale.x != oldScale.x ? 0 : (scale.y != oldScale.y ? 1 : 2);

                if(oldScale[axis] != 0.0f)
                    scale = oldScale * (scale[axis] / oldScale[axis]);
                else
                    scale = math::Vec3(scale[axis]);
            }

            transform.scale = scale;
            changed = true;
        }

        propertyLabel("");
        ImGui::Checkbox("Uniform scale", &m_uniformScale);

        ImGui::EndTable();

        if(changed)
            m_history.set(entity, transform, "Edit Transform");
        ImGui::Spacing();
    }

    void InspectorPanel::drawStaticMesh(engine::Entity entity)
    {
        engine::components::StaticMesh* staticMesh = entity.get<engine::components::StaticMesh>();

        if(!staticMesh)
            return;

        if(!ImGui::CollapsingHeader("Static Mesh", ImGuiTreeNodeFlags_DefaultOpen))
            return;

        ImGui::PushID("staticMesh");
        drawMeshField(staticMesh->mesh);
        ImGui::PopID();

        ImGui::Spacing();
    }

    void InspectorPanel::drawDirectionalLight(engine::Entity entity)
    {
        auto* light = entity.get<engine::components::DirectionalLight>();

        if(!light)
            return;

        bool keep = true;

        if(ImGui::CollapsingHeader("Directional Light", &keep, ImGuiTreeNodeFlags_DefaultOpen) && beginPropertyTable("##directionalLight"))
        {
            colorRow("Color", light->color);
            floatRow("Intensity", light->illuminance, 100.0f, 0.0f, 200000.0f, "%.0f lx");

            if(ImGui::IsItemHovered())
                ImGui::SetTooltip("Illuminance in lux. Direct sun ~100000, overcast ~10000, office ~500, full moon ~0.25. With a Sky in the scene this is the sunlight above the air: the air dims and reddens it when the sun is low");

            checkboxRow("Shadows", light->castShadow);
            ImGui::EndTable();
            ImGui::Spacing();
        }

        if(!keep)
            entity.remove<engine::components::DirectionalLight>();
    }

    void InspectorPanel::drawPointLight(engine::Entity entity)
    {
        auto* light = entity.get<engine::components::PointLight>();

        if(!light)
            return;

        bool keep = true;

        if(ImGui::CollapsingHeader("Point Light", &keep, ImGuiTreeNodeFlags_DefaultOpen) && beginPropertyTable("##pointLight"))
        {
            colorRow("Color", light->color);
            floatRow("Intensity", light->intensity, 0.5f, 0.0f, 100000.0f, "%.1f cd");

            if(ImGui::IsItemHovered())
                ImGui::SetTooltip("Luminous intensity in candela. Candle ~1, 800 lm bulb ~64");

            floatRow("Range", light->range, 0.05f, 0.01f, 1000.0f, "%.2f m");
            checkboxRow("Shadows", light->castShadow);
            ImGui::EndTable();
            ImGui::Spacing();
        }

        if(!keep)
            entity.remove<engine::components::PointLight>();
    }

    void InspectorPanel::drawSpotLight(engine::Entity entity)
    {
        auto* light = entity.get<engine::components::SpotLight>();

        if(!light)
            return;

        bool keep = true;

        if(ImGui::CollapsingHeader("Spot Light", &keep, ImGuiTreeNodeFlags_DefaultOpen) && beginPropertyTable("##spotLight"))
        {
            colorRow("Color", light->color);
            floatRow("Intensity", light->intensity, 0.5f, 0.0f, 100000.0f, "%.1f cd");

            if(ImGui::IsItemHovered())
                ImGui::SetTooltip("Luminous intensity in candela. Candle ~1, 800 lm bulb ~64");

            floatRow("Range", light->range, 0.05f, 0.01f, 1000.0f, "%.2f m");
            coneRows(light->innerConeAngle, light->outerConeAngle);
            checkboxRow("Shadows", light->castShadow);
            ImGui::EndTable();
            ImGui::Spacing();
        }

        if(!keep)
            entity.remove<engine::components::SpotLight>();
    }

    void InspectorPanel::drawSky(engine::Entity entity)
    {
        auto* sky = entity.get<engine::components::Sky>();

        if(!sky)
            return;

        bool keep = true;

        if(ImGui::CollapsingHeader("Sky", &keep, ImGuiTreeNodeFlags_DefaultOpen) && beginPropertyTable("##sky"))
        {
            floatRow("Haze", sky->haze, 0.01f, 0.0f, 20.0f, "%.2f");

            if(ImGui::IsItemHovered())
                ImGui::SetTooltip("Dust and moisture in the air. Clear day ~1, hazy ~4, 0 is pure blue air");

            colorRow("Ground", sky->groundColor);

            if(ImGui::IsItemHovered())
                ImGui::SetTooltip("Average colour of the land far away. It tints the horizon and the light that comes from below");

            floatRow("Sun size", sky->sunDiskSize, 0.005f, 0.05f, 20.0f, "%.2f\xC2\xB0");

            if(ImGui::IsItemHovered())
                ImGui::SetTooltip("Diameter of the sun disk in the sky. The real sun is 0.545\xC2\xB0. Its direction and brightness come from the directional light");

            floatRow("Clouds", sky->cloudCoverage, 0.005f, 0.0f, 1.0f, "%.2f");

            if(ImGui::IsItemHovered())
                ImGui::SetTooltip("How much of the sky the low clouds cover. 0 = none, 0.4 = scattered, 1 = overcast");

            floatRow("Density", sky->cloudDensity, 0.01f, 0.0f, 4.0f, "%.2f");
            floatRow("Altitude", sky->cloudAltitude, 10.0f, 200.0f, 6000.0f, "%.0f m");

            if(ImGui::IsItemHovered())
                ImGui::SetTooltip("Height of the bottom of the low clouds");

            floatRow("Cirrus", sky->highClouds, 0.005f, 0.0f, 1.0f, "%.2f");

            if(ImGui::IsItemHovered())
                ImGui::SetTooltip("Thin high clouds at 9 km. They stay lit after sunset");

            floatRow("Wind", sky->windSpeed, 0.1f, 0.0f, 200.0f, "%.1f m/s");
            floatRow("Wind dir", sky->windDirection, 0.5f, -360.0f, 360.0f, "%.0f\xC2\xB0");

            if(ImGui::IsItemHovered())
                ImGui::SetTooltip("Direction the clouds move to. 0\xC2\xB0 = +X, 90\xC2\xB0 = +Z");

            ImGui::EndTable();
            ImGui::Spacing();
        }

        if(!keep)
            entity.remove<engine::components::Sky>();
    }

    void InspectorPanel::drawMeshField(engine::MeshId& mesh)
    {
        const ImVec2 previewMin = ImGui::GetCursorScreenPos();
        const ImVec2 previewMax(previewMin.x + k_previewSize, previewMin.y + k_previewSize);

        ImDrawList* drawList = ImGui::GetWindowDrawList();
        drawList->AddRectFilled(previewMin, previewMax, ImGui::GetColorU32(ImGuiCol_FrameBg), ImGui::GetStyle().FrameRounding);
        drawList->AddRect(previewMin, previewMax, ImGui::GetColorU32(ImGuiCol_Border), ImGui::GetStyle().FrameRounding, 1.0f);

        const ImVec2 textSize = ImGui::CalcTextSize("Preview");
        drawList->AddText(ImVec2(previewMin.x + (k_previewSize - textSize.x) * 0.5f, previewMin.y + (k_previewSize - textSize.y) * 0.5f), ImGui::GetColorU32(ImGuiCol_TextDisabled), "Preview");

        ImGui::Dummy(ImVec2(k_previewSize, k_previewSize));
        ImGui::SameLine();

        ImGui::BeginGroup();

        const engine::Mesh* current = m_assets.get(mesh);

        ImGui::TextDisabled("Mesh");
        ImGui::TextUnformatted(meshName(current));

        if(current && ImGui::IsItemHovered())
            ImGui::SetTooltip("%s", meshName(current));

        if(ImGui::Button("Change"))
        {
            m_meshSearch[0] = '\0';
            ImGui::OpenPopup("##meshPicker");
        }

        drawMeshPicker(mesh);

        ImGui::EndGroup();
    }

    void InspectorPanel::drawMeshPicker(engine::MeshId& mesh)
    {
        ImGui::SetNextWindowSizeConstraints(ImVec2(240.0f, 0.0f), ImVec2(FLT_MAX, FLT_MAX));

        if(!ImGui::BeginPopup("##meshPicker"))
            return;

        if(ImGui::IsWindowAppearing())
            ImGui::SetKeyboardFocusHere();

        ImGui::SetNextItemWidth(-FLT_MIN);
        ImGui::InputTextWithHint("##search", "Search meshes...", m_meshSearch, sizeof(m_meshSearch));

        ImGui::Separator();

        const float listHeight = std::min(280.0f, (m_assets.getMeshCount() + 1) * ImGui::GetTextLineHeightWithSpacing() + ImGui::GetStyle().WindowPadding.y);

        if(ImGui::BeginChild("##meshes", ImVec2(0.0f, listHeight)))
        {
            if(ImGui::Selectable("None", !mesh.valid()))
            {
                mesh = {};
                ImGui::CloseCurrentPopup();
            }

            m_assets.eachMesh([&](engine::MeshId id, const engine::Mesh& candidate)
            {
                const char* name = meshName(&candidate);

                if(!containsIgnoreCase(name, m_meshSearch))
                    return;

                ImGui::PushID(static_cast<int>(id.index));

                if(ImGui::Selectable(name, id == mesh))
                {
                    mesh = id;
                    ImGui::CloseCurrentPopup();
                }

                ImGui::PopID();
            });
        }

        ImGui::EndChild();
        ImGui::EndPopup();
    }

    void InspectorPanel::drawAddComponent(engine::Entity entity)
    {
        ImGui::Spacing();

        if(ImGui::Button("Add Component", ImVec2(ImGui::GetContentRegionAvail().x, 0.0f)))
            ImGui::OpenPopup("##addComponent");

        if(!ImGui::BeginPopup("##addComponent"))
            return;

        const bool hasName = entity.get<engine::components::Name>() != nullptr;
        const bool hasMesh = entity.get<engine::components::StaticMesh>() != nullptr;

        if(ImGui::MenuItem("Name", nullptr, false, !hasName))
            entity.add<engine::components::Name>(engine::components::Name{"Entity"});

        if(ImGui::MenuItem("Static Mesh", nullptr, false, !hasMesh))
            entity.add<engine::components::StaticMesh>();

        const bool hasLight = entity.get<engine::components::DirectionalLight>() || entity.get<engine::components::PointLight>() || entity.get<engine::components::SpotLight>();
        const bool sceneHasSun = sceneHasDirectionalLight(entity);

        ImGui::Separator();

        if(ImGui::MenuItem("Directional Light", nullptr, false, !hasLight && !sceneHasSun))
            entity.add<engine::components::DirectionalLight>();

        if(ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
        {
            if(sceneHasSun)
                ImGui::SetTooltip("The scene already has a directional light");
            else if(hasLight)
                ImGui::SetTooltip("This entity already has a light");
        }

        if(ImGui::MenuItem("Point Light", nullptr, false, !hasLight))
            entity.add<engine::components::PointLight>();

        if(hasLight && ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
            ImGui::SetTooltip("This entity already has a light");

        if(ImGui::MenuItem("Spot Light", nullptr, false, !hasLight))
            entity.add<engine::components::SpotLight>();

        if(hasLight && ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
            ImGui::SetTooltip("This entity already has a light");

        const bool sceneHasOneSky = sceneHasSky(entity);

        ImGui::Separator();

        if(ImGui::MenuItem("Sky", nullptr, false, !sceneHasOneSky))
            entity.add<engine::components::Sky>();

        if(sceneHasOneSky && ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
            ImGui::SetTooltip("The scene already has a sky");

        ImGui::EndPopup();
    }
} //namespace vlx::editor
