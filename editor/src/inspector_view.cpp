#include "inspector_view.hpp"

#include "icons.hpp"
#include "mesh_picker.hpp"

#include "engine/components/light.hpp"
#include "engine/components/light_probes.hpp"
#include "engine/components/name.hpp"
#include "engine/components/sky.hpp"
#include "engine/components/static_mesh.hpp"

#include "vellumix/ui/button.hpp"
#include "vellumix/ui/label.hpp"
#include "vellumix/ui/menu.hpp"
#include "vellumix/ui/scroll_area.hpp"
#include "vellumix/ui/section.hpp"
#include "vellumix/ui/text_field.hpp"

#include <algorithm>
#include <format>
#include <utility>

namespace vlx::editor
{
    namespace components = engine::components;

    namespace
    {
        constexpr float k_nameWidth = 64.0f;
        constexpr float k_gap = 8.0f;

        template<typename... Components>
        uint32_t findComponents(engine::Entity entity)
        {
            uint32_t found = 0;
            uint32_t bit = 1;
            ((found |= entity.get<Components>() ? bit : 0u, bit <<= 1), ...);
            return found;
        }

        template<typename Component>
        bool sceneHas(engine::Entity entity)
        {
            bool found = false;
            entity.getScene()->each<Component>([&found](engine::Entity, Component&) { found = true; });
            return found;
        }
    } //namespace

    InspectorView::InspectorView(SceneSelection& selection, engine::AssetStore& assets, history::History& history) : m_selection(selection), m_assets(assets), m_history(history)
    {
        setLayout({ui::Direction::Column, 0.0f, math::Vec2(k_gap)});

        m_placeholder = &add<ui::Label>("No entity selected");
        m_placeholder->setStyle(ui::TextStyle::Dim);

        m_area = &add<ui::ScrollArea>();
        m_area->setStretch(1.0f);
        m_area->setVisible(false);
        m_area->getContent().setLayout({ui::Direction::Column});
    }

    void InspectorView::update()
    {
        const engine::Entity entity = m_selection.getEntity();
        const uint32_t found = findComponents<components::Name, components::StaticMesh, components::DirectionalLight, components::PointLight, components::SpotLight, components::Sky, components::LightProbes>(entity);

        if(entity != m_entity || found != m_components)
            showEntity(entity, found);

        if(m_name && !m_name->isFocused())
            if(const std::string& name = m_entity.get<components::Name>()->value; name != m_name->getText())
                m_name->setText(name);

        for(PropertyList* list : m_lists)
            if(list->getParent()->isVisible())
                list->update();
    }

    void InspectorView::showEntity(engine::Entity entity, uint32_t found)
    {
        if(entity != m_entity)
            m_area->setScroll(0.0f);
        else if(containsFocus())
            requestFocus();

        if(m_content)
            m_content->deleteLater();

        m_entity = entity;
        m_components = found;
        m_content = nullptr;
        m_name = nullptr;
        m_lists.clear();

        m_placeholder->setVisible(!entity.isValid());
        m_area->setVisible(entity.isValid());

        if(!entity.isValid())
            return;

        m_content = &m_area->getContent().add<ui::Widget>();
        m_content->setLayout({ui::Direction::Column, k_gap});

        addHeader();
        addTransform();

        if(entity.get<components::StaticMesh>())
            addStaticMesh();

        if(entity.get<components::DirectionalLight>())
            addDirectionalLight();

        if(entity.get<components::PointLight>())
            addPointLight();

        if(entity.get<components::SpotLight>())
            addSpotLight();

        if(entity.get<components::Sky>())
            addSky();

        if(entity.get<components::LightProbes>())
            addLightProbes();

        addComponentButton();
    }

    void InspectorView::addHeader()
    {
        auto& row = m_content->add<ui::Widget>();
        row.setLayout({ui::Direction::Row, k_gap, {}, ui::Align::Center});

        if(m_entity.get<components::Name>())
        {
            m_name = &row.add<ui::TextField>(m_entity.get<components::Name>()->value);
            m_name->setPlaceholder("Name");
            m_name->setStretch(1.0f);
            m_name->onChanged = [this, entity = m_entity](const std::string& text) mutable
            {
                if(entity != m_selection.getEntity())
                    return;

                if(auto* name = entity.get<components::Name>())
                    name->value = text;

                if(onNameChanged)
                    onNameChanged(entity);
            };
        }
        else
        {
            auto& button = row.add<ui::Button>("Add name");
            button.setStretch(1.0f);
            button.onClicked = [this] { m_selection.getEntity().add<components::Name>({"Entity"}); };
        }

        row.add<ui::Label>(std::format("#{}", m_entity.getId().index)).setStyle(ui::TextStyle::Dim);
    }

    void InspectorView::addTransform()
    {
        const engine::Entity entity = m_entity;
        PropertyList& list = addProperties(addSection("Transform", icons::drawEntity), k_nameWidth);

        const auto getPosition = [this, entity] { return getTransform(entity).position; };
        const auto setPosition = [this, entity](math::Vec3 position)
        {
            components::Transform transform = getTransform(entity);
            transform.position = position;
            setTransform(entity, transform);
        };

        const auto getRotation = [this, entity]
        {
            syncRotation(entity);
            return m_rotationDegrees;
        };

        const auto setRotation = [this, entity](math::Vec3 degrees)
        {
            components::Transform transform = getTransform(entity);
            transform.rotation = math::fromEuler({math::radians(degrees.x), math::radians(degrees.y), math::radians(degrees.z)});
            m_rotationDegrees = degrees;
            m_rotationSource = transform.rotation;
            setTransform(entity, transform);
        };

        const auto getScale = [this, entity] { return getTransform(entity).scale; };
        const auto setScale = [this, entity](math::Vec3 value) { scale(entity, value); };
        const auto resetScale = [this, entity]
        {
            components::Transform transform = getTransform(entity);
            transform.scale = math::Vec3(1.0f);
            setTransform(entity, transform);
        };

        list.addVector("Position", {.speed = 0.05f, .decimals = 3}, getPosition, setPosition, [setPosition] { setPosition(math::Vec3(0.0f)); });
        list.addVector("Rotation", {.speed = 0.5f, .decimals = 1, .suffix = "\xC2\xB0"}, getRotation, setRotation, [setRotation] { setRotation(math::Vec3(0.0f)); });
        list.addVector("Scale", {.speed = 0.01f, .decimals = 3}, getScale, setScale, resetScale);
        list.addCheckbox("Uniform", makeProperty(m_uniformScale)).describe("Changing one axis of the scale changes all three");
    }

    void InspectorView::addStaticMesh()
    {
        const Property<engine::MeshId> mesh = bind(&components::StaticMesh::mesh);
        PropertyList& list = addProperties(addSection("Static Mesh", icons::drawMesh), k_nameWidth);
        PropertyRow& row = list.addRow("Mesh");

        auto& button = row.getContent().add<ui::Button>("");
        button.setStretch(1.0f);

        auto& picker = button.add<MeshPicker>(m_assets);
        picker.onPicked = [mesh](engine::MeshId picked) { mesh() = picked; };

        button.onClicked = [mesh, &picker]
        {
            picker.setMesh(mesh());
            picker.openBelow();
        };

        row.onUpdate = [this, mesh, &button]
        {
            const std::string name = MeshPicker::getName(m_assets.get(mesh()));

            if(name == button.getText())
                return;

            button.setText(name);
            button.setTooltip(name);
        };
    }

    void InspectorView::addDirectionalLight()
    {
        using Light = components::DirectionalLight;
        PropertyList& list = addProperties(addRemovableSection<Light>("Directional Light", icons::drawLight), k_nameWidth);

        list.addColor("Color", bind(&Light::color));
        list.addNumber("Intensity", {.min = 0.0f, .max = 200000.0f, .speed = 100.0f, .decimals = 0, .suffix = " lx"}, bind(&Light::illuminance))
            .describe("Illuminance in lux. Direct sun ~100000, overcast ~10000, office ~500, full moon ~0.25.\nWith a Sky in the scene this is the sunlight above the air: the air dims and reddens it when the sun is low.");
        list.addCheckbox("Shadows", bind(&Light::castShadow));
    }

    void InspectorView::addPointLight()
    {
        using Light = components::PointLight;
        PropertyList& list = addProperties(addRemovableSection<Light>("Point Light", icons::drawLight), k_nameWidth);

        list.addColor("Color", bind(&Light::color));
        list.addNumber("Intensity", {.min = 0.0f, .max = 100000.0f, .speed = 0.1f, .decimals = 1, .suffix = " cd", .growing = true}, bind(&Light::intensity))
            .describe("Luminous intensity in candela. Candle ~1, 800 lm bulb ~64");
        list.addNumber("Range", {.min = 0.01f, .max = 1000.0f, .speed = 0.05f, .suffix = " m"}, bind(&Light::range));
        list.addCheckbox("Shadows", bind(&Light::castShadow))
            .describe("A point light looks in 6 directions, so its shadows cost as much as 6 spots.");
    }

    void InspectorView::addSpotLight()
    {
        using Light = components::SpotLight;
        const Property<float> inner = bind(&Light::innerConeAngle);
        const Property<float> outer = bind(&Light::outerConeAngle);
        const NumberStyle angle{.min = 0.0f, .max = 89.0f, .speed = 0.2f, .decimals = 1, .suffix = "\xC2\xB0"};
        PropertyList& list = addProperties(addRemovableSection<Light>("Spot Light", icons::drawLight), k_nameWidth);

        list.addColor("Color", bind(&Light::color));
        list.addNumber("Intensity", {.min = 0.0f, .max = 100000.0f, .speed = 0.1f, .decimals = 1, .suffix = " cd", .growing = true}, bind(&Light::intensity))
            .describe("Luminous intensity in candela. Candle ~1, 800 lm bulb ~64");
        list.addNumber("Range", {.min = 0.01f, .max = 1000.0f, .speed = 0.05f, .suffix = " m"}, bind(&Light::range));
        list.addNumber("Inner", angle, [inner] { return math::degrees(inner()); }, [inner, outer](float degrees) { inner() = std::min(math::radians(degrees), outer()); })
            .describe("Half of the angle that gets the full light");
        list.addNumber("Outer", angle, [outer] { return math::degrees(outer()); }, [inner, outer](float degrees) { outer() = std::max(math::radians(degrees), inner()); })
            .describe("Half of the angle where the light ends");
        list.addCheckbox("Shadows", bind(&Light::castShadow))
            .describe("Shadows get blurry when the outer cone is wider than about 60 degrees.");
    }

    void InspectorView::addSky()
    {
        using Sky = components::Sky;
        const NumberStyle share{.min = 0.0f, .max = 1.0f, .speed = 0.005f};
        PropertyList& list = addProperties(addRemovableSection<Sky>("Sky", icons::drawSky), k_nameWidth);

        list.addNumber("Haze", {.min = 0.0f, .max = 20.0f, .speed = 0.01f}, bind(&Sky::haze))
            .describe("Dust and moisture in the air. Clear day ~1, hazy ~4, 0 is pure blue air");
        list.addColor("Ground", bind(&Sky::groundColor))
            .describe("Average colour of the land far away.\nIt tints the horizon and the light that comes from below.");
        list.addNumber("Sun size", {.min = 0.05f, .max = 20.0f, .speed = 0.005f, .suffix = "\xC2\xB0"}, bind(&Sky::sunDiskSize))
            .describe("Diameter of the sun disk in the sky. The real sun is 0.545\xC2\xB0.\nIts direction and brightness come from the directional light.");
        list.addNumber("Clouds", share, bind(&Sky::cloudCoverage))
            .describe("How much of the sky the low clouds cover. 0 = none, 0.4 = scattered, 1 = overcast");
        list.addNumber("Density", {.min = 0.0f, .max = 4.0f, .speed = 0.01f}, bind(&Sky::cloudDensity));
        list.addNumber("Altitude", {.min = 200.0f, .max = 6000.0f, .speed = 10.0f, .decimals = 0, .suffix = " m"}, bind(&Sky::cloudAltitude))
            .describe("Height of the bottom of the low clouds");
        list.addNumber("Cirrus", share, bind(&Sky::highClouds))
            .describe("Thin high clouds at 9 km. They stay lit after sunset");
        list.addNumber("Wind", {.min = 0.0f, .max = 200.0f, .speed = 0.1f, .decimals = 1, .suffix = " m/s"}, bind(&Sky::windSpeed));
        list.addNumber("Wind dir", {.min = -360.0f, .max = 360.0f, .speed = 0.5f, .decimals = 0, .suffix = "\xC2\xB0"}, bind(&Sky::windDirection))
            .describe("Direction the clouds move to. 0\xC2\xB0 = +X, 90\xC2\xB0 = +Z");
    }

    void InspectorView::addLightProbes()
    {
        constexpr float k_wideNameWidth = 104.0f;

        using Probes = components::LightProbes;
        const NumberStyle strength{.min = 0.0f, .max = 4.0f, .speed = 0.01f};
        PropertyList& list = addProperties(addRemovableSection<Probes>("Light Probes", icons::drawLightProbes), k_wideNameWidth);

        list.addChoice("Spacing", {0.5f, 0.75f, 1.0f, 1.5f, 2.0f, 3.0f}, " m", bind(&Probes::spacing))
            .describe("Distance between probes. Closer catches smaller rooms and thinner walls, half the distance is 8 times the probes.\nA new value starts all probes again.");
        list.addChoice("Detail", {8.0f, 16.0f, 32.0f}, " px", bind(&Probes::detail))
            .describe("Pixels of each of the six pictures a probe takes. More catches smaller windows, double is 4 times the video memory.\nA new value starts all probes again.");
        list.addNumber("Bounce strength", strength, bind(&Probes::bounceStrength))
            .describe("How much light a surface gives on. 1 is what its colour says, 0 leaves only the sky.");
        list.addNumber("Glow light", strength, bind(&Probes::glowStrength))
            .describe("How much light glowing materials give to the room. 0 = they glow, but light nothing.");
        list.addNumber("Leak protection", {.min = 0.0f, .max = 1.0f, .speed = 0.005f}, bind(&Probes::leakProtection))
            .describe("How strongly a probe behind a wall is ignored. 0 lets light through walls.");
        list.addNumber("Reaction speed", {.min = 0.1f, .max = 60.0f, .speed = 0.05f, .decimals = 1}, bind(&Probes::reactionSpeed))
            .describe("How fast the light follows a change. At 4 it takes about a second.");
    }

    void InspectorView::addComponentButton()
    {
        auto& button = m_content->add<ui::Button>("Add Component");
        auto& menu = button.add<ui::Menu>();
        menu.onOpening = [this, &button, &menu]
        {
            menu.setMinWidth(button.getSize().x);
            fillComponentMenu(menu);
        };

        button.onClicked = [&menu] { menu.openBelow(); };
    }

    void InspectorView::fillComponentMenu(ui::Menu& menu)
    {
        engine::Entity entity = m_selection.getEntity();
        menu.clear();

        if(!entity.isValid())
            return;

        const bool hasLight = entity.get<components::DirectionalLight>() || entity.get<components::PointLight>() || entity.get<components::SpotLight>();
        const std::string added = "already added";
        const std::string inScene = "already in the scene";
        const std::string light = hasLight ? "has a light" : "";

        addMenuItem<components::Name>(menu, "Name", entity.get<components::Name>() ? added : "", {"Entity"});
        addMenuItem<components::StaticMesh>(menu, "Static Mesh", entity.get<components::StaticMesh>() ? added : "");
        menu.addSeparator();
        addMenuItem<components::DirectionalLight>(menu, "Directional Light", sceneHas<components::DirectionalLight>(entity) ? inScene : light);
        addMenuItem<components::PointLight>(menu, "Point Light", light);
        addMenuItem<components::SpotLight>(menu, "Spot Light", light);
        menu.addSeparator();
        addMenuItem<components::Sky>(menu, "Sky", sceneHas<components::Sky>(entity) ? inScene : "");
        addMenuItem<components::LightProbes>(menu, "Light Probes", sceneHas<components::LightProbes>(entity) ? inScene : "")
            .setTooltip("Points around the camera that measure the light at each place: sky through windows and doors,\nand sun, lamps and glow bouncing off walls. One is enough for the whole scene, it does not matter where.");
    }

    ui::Section& InspectorView::addSection(const std::string& title, ui::IconFunction icon)
    {
        auto& section = m_content->add<ui::Section>(title);
        section.setIcon(icon);
        section.setOpen(!m_closedSections.contains(title));
        section.onToggled = [this, title](bool open)
        {
            if(open)
                m_closedSections.erase(title);
            else
                m_closedSections.insert(title);
        };

        return section;
    }

    PropertyList& InspectorView::addProperties(ui::Section& section, float nameWidth)
    {
        m_lists.push_back(&section.getContent().add<PropertyList>(nameWidth));
        return *m_lists.back();
    }

    template<typename Component>
    ui::Section& InspectorView::addRemovableSection(const std::string& title, ui::IconFunction icon)
    {
        constexpr float k_buttonSize = 22.0f;

        ui::Section& section = addSection(title, icon);
        auto& button = section.getActions().add<ui::Button>("");
        button.setIcon(icons::drawCross);
        button.setSize(math::Vec2(k_buttonSize));
        button.setTooltip("Remove " + title);
        button.onClicked = [this] { m_selection.getEntity().remove<Component>(); };
        return section;
    }

    template<typename Component>
    ui::MenuItem& InspectorView::addMenuItem(ui::Menu& menu, std::string text, std::string obstacle, Component value)
    {
        const bool isPossible = obstacle.empty();
        ui::MenuItem& item = menu.addItem(std::move(text), std::move(obstacle));
        item.setEnabled(isPossible);
        item.onClicked = [this, value = std::move(value)]
        {
            if(engine::Entity entity = m_selection.getEntity(); entity.isValid())
                entity.add<Component>(value);
        };

        return item;
    }

    template<typename Component, typename T>
    Property<T> InspectorView::bind(T Component::* member)
    {
        return [this, entity = m_entity, member]() mutable -> T&
        {
            static Component s_removed;
            Component* component = entity == m_selection.getEntity() ? entity.get<Component>() : nullptr;
            return (component ? *component : s_removed).*member;
        };
    }

    components::Transform InspectorView::getTransform(engine::Entity entity) const
    {
        return entity.isValid() && entity == m_selection.getEntity() ? entity.transform() : components::Transform{};
    }

    void InspectorView::setTransform(engine::Entity entity, const components::Transform& transform)
    {
        if(entity == m_selection.getEntity())
            m_history.set(entity, transform, "Edit Transform");
    }

    void InspectorView::syncRotation(engine::Entity entity)
    {
        const math::Quat rotation = getTransform(entity).rotation;

        if(entity == m_rotationEntity && rotation == m_rotationSource)
            return;

        const math::Vec3 radians = math::eulerAngles(rotation);

        m_rotationEntity = entity;
        m_rotationSource = rotation;
        m_rotationDegrees = math::Vec3(math::degrees(radians.x), math::degrees(radians.y), math::degrees(radians.z)) + math::Vec3(0.0f);
    }

    void InspectorView::scale(engine::Entity entity, math::Vec3 value)
    {
        components::Transform transform = getTransform(entity);
        const math::Vec3 old = transform.scale;

        if(m_uniformScale)
        {
            const int axis = value.x != old.x ? 0 : (value.y != old.y ? 1 : 2);
            value = old[axis] != 0.0f ? old * (value[axis] / old[axis]) : math::Vec3(value[axis]);
        }

        transform.scale = value;
        setTransform(entity, transform);
    }
} //namespace vlx::editor
