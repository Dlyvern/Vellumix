#include "inspector_view.hpp"

#include "collider_fit.hpp"
#include "icons.hpp"
#include "mesh_picker.hpp"

#include "engine/components/always_loaded.hpp"
#include "engine/components/camera.hpp"
#include "engine/components/fog.hpp"
#include "engine/components/light.hpp"
#include "engine/components/light_probes.hpp"
#include "engine/components/name.hpp"
#include "engine/components/physics.hpp"
#include "engine/components/scripts.hpp"
#include "engine/components/sky.hpp"
#include "engine/components/static_mesh.hpp"
#include "engine/components/wind.hpp"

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
        constexpr float k_nameWidth = 104.0f;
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

    InspectorView::InspectorView(SceneSelection& selection, engine::AssetStore& assets, engine::ModelLoader& models, const engine::assets::AssetDatabase& database, AssetPictures& pictures, const engine::script::ScriptRegistry& registry, history::History& history, LightProbeFill& probeFill)
        : m_selection(selection), m_assets(assets), m_models(models), m_database(database), m_pictures(pictures), m_registry(registry), m_history(history), m_probeFill(probeFill)
    {
        setLayout({ui::Direction::Column, 0.0f, math::Vec2(k_gap)});

        m_placeholder = &add<ui::Label>("No entity selected");
        m_placeholder->setStyle(ui::TextStyle::Dim);

        m_area = &add<ui::ScrollArea>();
        m_area->setStretch(1.0f);
        m_area->setVisible(false);
        m_area->getContent().setLayout({ui::Direction::Column});
    }

    void InspectorView::setScriptsLocked(bool locked)
    {
        m_outdated |= locked != m_scriptsLocked;
        m_scriptsLocked = locked;
    }

    void InspectorView::setScriptsBuilding(bool building)
    {
        m_outdated |= building != m_scriptsBuilding;
        m_scriptsBuilding = building;
    }

    void InspectorView::update()
    {
        const engine::Entity entity = m_selection.getEntity();
        const uint32_t found = findComponents<components::Name, components::StaticMesh, components::DirectionalLight, components::PointLight, components::SpotLight, components::Sky, components::LightProbes,
            components::RigidBody, components::BoxCollider, components::SphereCollider, components::CapsuleCollider, components::Camera, components::Fog, components::Wind>(entity);

        if(entity != m_entity || found != m_components || getScripts(entity) != m_scripts || m_outdated)
            showEntity(entity, found);

        if(m_name && !m_name->isFocused())
            if(const std::string& name = m_entity.get<components::Name>()->value; name != m_name->getText())
                m_name->setText(name);

        for(PropertyList* list : m_lists)
            if(list->getParent()->isVisible())
                list->update();

        if(m_materials)
        {
            m_materials->update();
            m_materialSection->setVisible(!m_materials->isEmpty());
        }
    }

    void InspectorView::showEntity(engine::Entity entity, uint32_t found)
    {
        if(entity.getId() != m_entity.getId())
            m_area->setScroll(0.0f);
        else if(containsFocus())
            requestFocus();

        if(m_content)
            m_content->deleteLater();

        m_entity = entity;
        m_components = found;
        m_scripts = getScripts(entity);
        m_outdated = false;
        m_content = nullptr;
        m_name = nullptr;
        m_materialSection = nullptr;
        m_materials = nullptr;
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
        {
            addStaticMesh();
            addMaterials();
        }

        if(entity.get<components::Camera>())
            addCamera();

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

        if(entity.get<components::Fog>())
            addFog();

        if(entity.get<components::Wind>())
            addWind();

        if(entity.get<components::RigidBody>())
            addRigidBody();

        if(entity.get<components::BoxCollider>())
            addBoxCollider();

        if(entity.get<components::SphereCollider>())
            addSphereCollider();

        if(entity.get<components::CapsuleCollider>())
            addCapsuleCollider();

        if(!m_scripts.empty())
            addScripts();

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
        PropertyList& list = addProperties(addSection("Transform", icons::drawEntity));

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
        list.addCheckbox("Uniform scale", makeProperty(m_uniformScale)).describe("Changing one axis of the scale changes all three");
        addAlwaysLoaded(list);
    }

    void InspectorView::addAlwaysLoaded(PropertyList& list)
    {
        const bool isWorldWide = findComponents<components::Camera, components::DirectionalLight, components::Fog, components::LightProbes, components::Sky, components::Wind>(m_entity) != 0;

        const auto isLoaded = [entity = m_entity, isWorldWide]() mutable { return isWorldWide || entity.get<components::AlwaysLoaded>(); };
        const auto change = [this, entity = m_entity](bool value) mutable
        {
            if(entity != m_selection.getEntity())
                return;

            if(value)
                entity.add<components::AlwaysLoaded>();
            else
                entity.remove<components::AlwaysLoaded>();
        };

        list.addCheckbox("Always loaded", isLoaded, change)
            .describe("Off = the object belongs to the cell of the World Map where it stands, and is loaded and unloaded with it.\nOn = it and its children are always there, wherever the camera is. For things the whole world needs, like a game manager or a tower that is seen from everywhere.\nCameras, sun, sky, fog, wind and light probes are always loaded.")
            .enableIf([isWorldWide] { return !isWorldWide; });
    }

    void InspectorView::addStaticMesh()
    {
        const Property<engine::MeshId> mesh = bind(&components::StaticMesh::mesh);
        PropertyList& list = addProperties(addSection("Static Mesh", icons::drawMesh));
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

    void InspectorView::addMaterials()
    {
        m_materialSection = &addSection("Materials", icons::drawMaterial);
        m_materials = &m_materialSection->getContent().add<MaterialSlots>(m_selection, m_assets, m_models, m_database, m_pictures);
        m_materials->onOpened = [this](const std::filesystem::path& material)
        {
            if(onMaterialOpened)
                onMaterialOpened(material);
        };
    }

    void InspectorView::addCamera()
    {
        using Camera = components::Camera;
        const Property<float> nearPlane = bind(&Camera::nearPlane);
        const Property<float> farPlane = bind(&Camera::farPlane);
        PropertyList& list = addProperties(addRemovableSection<Camera>("Camera", icons::drawCamera));

        list.addNumber("Field of view", {.min = 1.0f, .max = 179.0f, .speed = 0.2f, .decimals = 1, .suffix = "\xC2\xB0"}, bind(&Camera::fieldOfView))
            .describe("How much the camera sees from top to bottom. 60 is common for games, less zooms in.");
        list.addNumber("Near limit", {.min = 0.001f, .max = 1000.0f, .speed = 0.001f, .decimals = 3, .suffix = " m", .growing = true}, nearPlane, [nearPlane, farPlane](float value) { nearPlane() = std::min(value, farPlane()); })
            .describe("Things closer than this are cut off");
        list.addNumber("Far limit", {.min = 0.01f, .max = 100000.0f, .speed = 0.1f, .decimals = 1, .suffix = " m", .growing = true}, farPlane, [nearPlane, farPlane](float value) { farPlane() = std::max(value, nearPlane()); })
            .describe("Things farther away than this are cut off");

        PropertyRow& row = list.addRow("Used");
        auto& button = row.getContent().add<ui::Button>("");
        button.setStretch(1.0f);
        button.onClicked = [this]
        {
            if(engine::Entity entity = m_selection.getEntity(); entity.isValid())
                entity.getScene()->setActiveCamera(entity);
        };

        row.describe("The game is seen through one camera at a time, the active one.\nScripts can switch it with scene().setActiveCamera(entity).");
        row.onUpdate = [entity = m_entity, &button]
        {
            const bool isActive = entity.isValid() && entity.getScene()->getActiveCamera() == entity;
            const std::string text = isActive ? "Active Camera" : "Use This Camera";

            if(text == button.getText())
                return;

            button.setText(text);
            button.setEnabled(!isActive);
        };
    }

    void InspectorView::addDirectionalLight()
    {
        using Light = components::DirectionalLight;
        PropertyList& list = addProperties(addRemovableSection<Light>("Directional Light", icons::drawLight));

        list.addColor("Color", bind(&Light::color));
        list.addNumber("Intensity", {.min = 0.0f, .max = 200000.0f, .speed = 100.0f, .decimals = 0, .suffix = " lx"}, bind(&Light::illuminance))
            .describe("Illuminance in lux. Direct sun ~100000, overcast ~10000, office ~500, full moon ~0.25.\nWith a Sky in the scene this is the sunlight above the air: the air dims and reddens it when the sun is low.");
        list.addCheckbox("Shadows", bind(&Light::castShadow));
    }

    void InspectorView::addPointLight()
    {
        using Light = components::PointLight;
        PropertyList& list = addProperties(addRemovableSection<Light>("Point Light", icons::drawLight));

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
        PropertyList& list = addProperties(addRemovableSection<Light>("Spot Light", icons::drawLight));

        list.addColor("Color", bind(&Light::color));
        list.addNumber("Intensity", {.min = 0.0f, .max = 100000.0f, .speed = 0.1f, .decimals = 1, .suffix = " cd", .growing = true}, bind(&Light::intensity))
            .describe("Luminous intensity in candela. Candle ~1, 800 lm bulb ~64");
        list.addNumber("Range", {.min = 0.01f, .max = 1000.0f, .speed = 0.05f, .suffix = " m"}, bind(&Light::range));
        list.addNumber("Inner angle", angle, [inner] { return math::degrees(inner()); }, [inner, outer](float degrees) { inner() = std::min(math::radians(degrees), outer()); })
            .describe("Half of the angle that gets the full light");
        list.addNumber("Outer angle", angle, [outer] { return math::degrees(outer()); }, [inner, outer](float degrees) { outer() = std::max(math::radians(degrees), inner()); })
            .describe("Half of the angle where the light ends");
        list.addCheckbox("Shadows", bind(&Light::castShadow))
            .describe("Shadows get blurry when the outer cone is wider than about 60 degrees.");
    }

    void InspectorView::addSky()
    {
        using Sky = components::Sky;
        const NumberStyle share{.min = 0.0f, .max = 1.0f, .speed = 0.005f};
        PropertyList& list = addProperties(addRemovableSection<Sky>("Sky", icons::drawSky));

        list.addNumber("Haze", {.min = 0.0f, .max = 20.0f, .speed = 0.01f}, bind(&Sky::haze))
            .describe("Dust and moisture in the air. Clear day ~1, hazy ~4, 0 is pure blue air");
        list.addColor("Ground color", bind(&Sky::groundColor))
            .describe("Average colour of the land far away.\nIt tints the horizon and the light that comes from below.");
        list.addNumber("Sun size", {.min = 0.05f, .max = 20.0f, .speed = 0.005f, .suffix = "\xC2\xB0"}, bind(&Sky::sunDiskSize))
            .describe("Diameter of the sun disk in the sky. The real sun is 0.545\xC2\xB0.\nIts direction and brightness come from the directional light.");
        list.addNumber("Cloud cover", share, bind(&Sky::cloudCoverage))
            .describe("How much of the sky the low clouds cover. 0 = none, 0.4 = scattered, 1 = overcast");
        list.addNumber("Cloud density", {.min = 0.0f, .max = 4.0f, .speed = 0.01f}, bind(&Sky::cloudDensity));
        list.addNumber("Cloud altitude", {.min = 200.0f, .max = 6000.0f, .speed = 10.0f, .decimals = 0, .suffix = " m"}, bind(&Sky::cloudAltitude))
            .describe("Height of the bottom of the low clouds");
        list.addNumber("High clouds", share, bind(&Sky::highClouds))
            .describe("Thin high clouds at 9 km. They stay lit after sunset");
        list.addNumber("Wind speed", {.min = 0.0f, .max = 200.0f, .speed = 0.1f, .decimals = 1, .suffix = " m/s"}, bind(&Sky::windSpeed));
        list.addNumber("Wind direction", {.min = -360.0f, .max = 360.0f, .speed = 0.5f, .decimals = 0, .suffix = "\xC2\xB0"}, bind(&Sky::windDirection))
            .describe("Direction the clouds move to. 0\xC2\xB0 = +X, 90\xC2\xB0 = +Z");
    }

    void InspectorView::addLightProbes()
    {
        using Probes = components::LightProbes;
        const NumberStyle strength{.min = 0.0f, .max = 4.0f, .speed = 0.01f};
        PropertyList& list = addProperties(addRemovableSection<Probes>("Light Probes", icons::drawLightProbes));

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

        addProbeFill(list);
    }

    void InspectorView::addProbeFill(PropertyList& list)
    {
        PropertyRow& row = list.addRow("Whole scene");
        auto& button = row.getContent().add<ui::Button>("");
        button.setStretch(1.0f);
        button.onClicked = [this]
        {
            if(m_probeFill.isFilling())
                m_probeFill.stop();
            else
                m_probeFill.start();
        };

        row.describe("Takes the pictures of every place next to a surface now, so nothing has to fill in while you fly or play.\nIt starts at the camera, goes through every opening and then looks for closed rooms. After that it calculates the light everywhere, meanwhile the viewport stands still.\nPictures and light are saved with the scene. After a change of the scene or the sun press it again, only missing pictures are taken.");
        row.onUpdate = [this, &button]
        {
            const bool filling = m_probeFill.isFilling();
            const std::string text = filling ? "Stop" : "Fill Whole Scene";
            button.setEnabled(filling || m_probeFill.findObstacle().empty());

            if(text != button.getText())
                button.setText(text);
        };

        list.addText([this] { return m_probeFill.describe(); })
            .describe("Each place takes about 14 KB on the disk, 5 GB of the disk always stay free.\nA scene without a file has to fit into Edit > Settings > Light probes > Memory for visited places, so save it first.\nA larger Spacing needs far fewer places, twice the distance about a quarter.");
    }

    void InspectorView::addFog()
    {
        using Fog = components::Fog;
        PropertyList& list = addProperties(addRemovableSection<Fog>("Fog", icons::drawFog));

        list.addColor("Color", bind(&Fog::color))
            .describe("Colour of the fog itself. Its light comes from the sun, the sky and lamps, so at night it only glows near lamps.");
        list.addNumber("Density", {.min = 0.0f, .max = 10.0f, .speed = 0.0005f, .decimals = 4}, bind(&Fog::density))
            .describe("How thick the fog is. 0.02 = you see about 200 m, twice as much = half as far. 0 = no fog");
        list.addNumber("Height", {.min = -10000.0f, .max = 10000.0f, .speed = 0.05f, .suffix = " m"}, bind(&Fog::height))
            .describe("Below this height the fog is at full density, above it gets thinner.");
        list.addNumber("Fade distance", {.min = 0.01f, .max = 10000.0f, .speed = 0.05f, .suffix = " m"}, bind(&Fog::fade))
            .describe("How far above the height only a third of the fog is left.\nSmall = mist that lies on the ground, large = fog up to the sky.");
        list.addNumber("Sun glow", {.min = 0.0f, .max = 0.95f, .speed = 0.005f}, bind(&Fog::sunGlow))
            .describe("How strongly the fog glows around the sun and around lamps. 0 = equally bright on all sides");
    }

    void InspectorView::addWind()
    {
        using Wind = components::Wind;
        PropertyList& list = addProperties(addRemovableSection<Wind>("Wind", icons::drawWind));

        list.addNumber("Direction", {.min = -360.0f, .max = 360.0f, .speed = 0.5f, .decimals = 0, .suffix = "\xC2\xB0"}, bind(&Wind::direction))
            .describe("Where the wind blows to. 0\xC2\xB0 = +X, 90\xC2\xB0 = +Z");
        list.addNumber("Strength", {.min = 0.0f, .max = 60.0f, .speed = 0.05f, .decimals = 1, .suffix = " m/s"}, bind(&Wind::strength))
            .describe("Light breeze ~2, fresh wind ~8, storm ~20, 0 = no wind.\nOnly meshes with a Sway above 0 bend (Import Settings of the model) and only materials with a Flutter above 0 tremble (material file).\nThe clouds have their own wind in the Sky.");
        list.addNumber("Gusts", {.min = 0.0f, .max = 1.0f, .speed = 0.005f}, bind(&Wind::gusts))
            .describe("Waves of strong and weak wind that travel through the scene.\n0 = the same wind everywhere, 1 = from nearly calm to nearly twice the Strength.");
    }

    void InspectorView::addRigidBody()
    {
        using Body = components::RigidBody;
        const Property<bool> kinematic = bind(&Body::kinematic);
        const auto isDynamic = [kinematic] { return !kinematic(); };
        const NumberStyle damping{.min = 0.0f, .max = 100.0f, .speed = 0.005f};
        PropertyList& list = addProperties(addRemovableSection<Body>("Rigid Body", icons::drawRigidBody));

        list.addText([] { return "Needs a collider, here or in a child"; })
            .showIf([entity = m_entity] { return !hasCollider(entity); });
        list.addNumber("Mass", {.min = 0.001f, .max = 1000000.0f, .speed = 0.05f, .suffix = " kg", .growing = true}, bind(&Body::mass))
            .enableIf(isDynamic);
        list.addNumber("Gravity scale", {.min = -100.0f, .max = 100.0f, .speed = 0.01f, .suffix = " x"}, bind(&Body::gravityScale))
            .describe("How strongly gravity pulls this body. 1 = normal, 0 = floats, below 0 = falls up")
            .enableIf(isDynamic);
        list.addNumber("Damping", damping, bind(&Body::linearDamping))
            .describe("How fast the body loses speed by itself, like in air or water. 0 = never")
            .enableIf(isDynamic);
        list.addNumber("Spin damping", damping, bind(&Body::angularDamping))
            .describe("How fast the body stops turning by itself. 0 = never")
            .enableIf(isDynamic);
        list.addCheckbox("Kinematic", kinematic)
            .describe("Only scripts move it, not physics. It pushes and carries other bodies.\nMove it in onFixedUpdate, otherwise bodies on it slide.");
        list.addCheckbox("Fast object", bind(&Body::continuousCollision))
            .describe("For small fast things like bullets: checks the whole way, so they do not fly through thin walls. Costs more.")
            .enableIf(isDynamic);
    }

    void InspectorView::addBoxCollider()
    {
        using Box = components::BoxCollider;
        const Property<math::Vec3> center = bind(&Box::center);
        const Property<math::Vec3> size = bind(&Box::size);
        PropertyList& list = addProperties(addRemovableSection<Box>("Box Collider", icons::drawCollider));

        list.addVector("Center", {.speed = 0.01f}, center, [center](math::Vec3 value) { center() = value; }, [this, center] { center() = fitCollider().getBox().center; });
        list.addVector("Size", {.min = 0.001f, .speed = 0.01f}, size, [size](math::Vec3 value) { size() = value; }, [this, size] { size() = fitCollider().getBox().size; })
            .describe("Before the scale of the entity. The arrow fits it to the mesh.");
        addSurface<Box>(list);
    }

    void InspectorView::addSphereCollider()
    {
        using Sphere = components::SphereCollider;
        const Property<math::Vec3> center = bind(&Sphere::center);
        PropertyList& list = addProperties(addRemovableSection<Sphere>("Sphere Collider", icons::drawCollider));

        list.addVector("Center", {.speed = 0.01f}, center, [center](math::Vec3 value) { center() = value; }, [this, center] { center() = fitCollider().getSphere().center; });
        list.addNumber("Radius", {.min = 0.001f, .max = 100000.0f, .speed = 0.01f, .decimals = 3, .suffix = " m"}, bind(&Sphere::radius))
            .describe("Before the scale of the entity. It always stays round: the largest scale counts.");
        addSurface<Sphere>(list);
    }

    void InspectorView::addCapsuleCollider()
    {
        using Capsule = components::CapsuleCollider;
        const Property<math::Vec3> center = bind(&Capsule::center);
        const NumberStyle length{.min = 0.001f, .max = 100000.0f, .speed = 0.01f, .decimals = 3, .suffix = " m"};
        PropertyList& list = addProperties(addRemovableSection<Capsule>("Capsule Collider", icons::drawCollider));

        list.addVector("Center", {.speed = 0.01f}, center, [center](math::Vec3 value) { center() = value; }, [this, center] { center() = fitCollider().getCapsule().center; });
        list.addNumber("Radius", length, bind(&Capsule::radius));
        list.addNumber("Height", length, bind(&Capsule::height))
            .describe("From end to end, along the Y axis. Never less than two times the radius.");
        addSurface<Capsule>(list);
    }

    template<typename Collider>
    void InspectorView::addSurface(PropertyList& list)
    {
        list.addNumber("Friction", {.min = 0.0f, .max = 10.0f, .speed = 0.005f}, bind(&Collider::friction))
            .describe("0 = ice, 0.5 = wood, 1 = rubber. Both surfaces that touch count.");
        list.addNumber("Bounciness", {.min = 0.0f, .max = 1.0f, .speed = 0.005f}, bind(&Collider::bounciness))
            .describe("How much speed is left after a bounce. 0 = none, 1 = all. The bouncier surface counts.");
    }

    ColliderFit InspectorView::fitCollider() const
    {
        return ColliderFit(m_selection.getEntity(), m_assets);
    }

    bool InspectorView::hasCollider(engine::Entity entity)
    {
        if(entity.get<components::BoxCollider>() || entity.get<components::SphereCollider>() || entity.get<components::CapsuleCollider>())
            return true;

        bool found = false;
        entity.eachChild([&found](engine::Entity child) { found = found || (!child.get<components::RigidBody>() && hasCollider(child)); });
        return found;
    }

    void InspectorView::addScripts()
    {
        constexpr float k_buttonSize = 22.0f;

        ui::Widget& content = addSection("Scripts", icons::drawScript).getContent();

        for(size_t index = 0; index < m_scripts.size(); ++index)
        {
            const std::string& name = m_scripts[index];
            auto& row = content.add<ui::Widget>();
            row.setLayout({ui::Direction::Row, k_gap, {}, ui::Align::Center});

            auto& label = row.add<ui::Label>(name);
            label.setElide(ui::Elide::End);
            label.setStretch(1.0f);
            label.setTooltip(name);

            if(!m_registry.has(name) && !m_scriptsBuilding)
            {
                label.setText(name + " (missing)");
                label.setStyle(ui::TextStyle::Warning);
                label.setTooltip("No script with the name " + name + " is registered, so it does not run.\nThe name stays in the scene until you remove it.");
            }

            auto& button = row.add<ui::Button>("");
            button.setIcon(icons::drawCross);
            button.setSize(math::Vec2(k_buttonSize));
            button.setTooltip("Remove " + name);
            button.setEnabled(!m_scriptsLocked);
            button.onClicked = [this, index] { removeScript(index); };
        }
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
        addMenuItem<components::Camera>(menu, "Camera", entity.get<components::Camera>() ? added : "")
            .setTooltip("The game is seen through this entity while the scene plays.\nIt looks along its blue axis, away from the arrow. The first camera of a scene is the active one.");
        fillScriptMenu(menu.addMenu("Scripts"));
        menu.addSeparator();
        addMenuItem<components::DirectionalLight>(menu, "Directional Light", sceneHas<components::DirectionalLight>(entity) ? inScene : light);
        addMenuItem<components::PointLight>(menu, "Point Light", light);
        addMenuItem<components::SpotLight>(menu, "Spot Light", light);
        menu.addSeparator();
        addMenuItem<components::RigidBody>(menu, "Rigid Body", entity.get<components::RigidBody>() ? added : "")
            .setTooltip("Lets physics move this entity while the scene plays. Needs a collider too.\nAn entity with only a collider is solid and never moves.");
        addMenuItem<components::BoxCollider>(menu, "Box Collider", entity.get<components::BoxCollider>() ? added : "", fitCollider().getBox());
        addMenuItem<components::SphereCollider>(menu, "Sphere Collider", entity.get<components::SphereCollider>() ? added : "", fitCollider().getSphere());
        addMenuItem<components::CapsuleCollider>(menu, "Capsule Collider", entity.get<components::CapsuleCollider>() ? added : "", fitCollider().getCapsule());
        menu.addSeparator();
        addMenuItem<components::Sky>(menu, "Sky",sceneHas<components::Sky>(entity) ? inScene : "");
        addMenuItem<components::LightProbes>(menu, "Light Probes", sceneHas<components::LightProbes>(entity) ? inScene : "")
            .setTooltip("Points around the camera that measure the light at each place: sky through windows and doors,\nand sun, lamps and glow bouncing off walls. One is enough for the whole scene, it does not matter where.");
        addMenuItem<components::Fog>(menu, "Fog", sceneHas<components::Fog>(entity) ? inScene : "")
            .setTooltip("Fog over the whole scene, or mist that lies on the ground.\nOne is enough, it does not matter where: the height is a setting of the fog.\nAdd Light Probes too, so that the fog in closed rooms gets as dark as the room.");
        addMenuItem<components::Wind>(menu, "Wind", sceneHas<components::Wind>(entity) ? inScene : "")
            .setTooltip("Bends the plants of the whole scene. One is enough, it does not matter where.\nSway bends a plant: Import Settings of its model > Meshes.\nFlutter makes its leaves tremble: open its material file.");
    }

    void InspectorView::fillScriptMenu(ui::Menu& menu)
    {
        if(m_scriptsLocked)
        {
            menu.addItem("Stop playing first").setEnabled(false);
            return;
        }

        const std::vector<std::string> names = m_registry.getNames();

        if(names.empty())
            menu.addItem(m_scriptsBuilding ? "The scripts are being built" : "No scripts are registered").setEnabled(false);

        for(const std::string& name : names)
        {
            const bool isAdded = std::ranges::find(m_scripts, name) != m_scripts.end();
            ui::MenuItem& item = menu.addItem(name, isAdded ? "already added" : "");
            item.setEnabled(!isAdded);
            item.onClicked = [this, name] { addScript(name); };
        }

        menu.addSeparator();
        ui::MenuItem& create = menu.addItem("New Script...");
        create.setEnabled(onNewScriptRequested != nullptr);
        create.onClicked = onNewScriptRequested;
    }

    const std::vector<std::string>& InspectorView::getScripts(engine::Entity entity) const
    {
        static const std::vector<std::string> s_none;
        const auto* scripts = entity.get<components::Scripts>();
        return scripts ? scripts->names : s_none;
    }

    void InspectorView::addScript(const std::string& name)
    {
        engine::Entity entity = m_selection.getEntity();

        if(!entity.isValid() || std::ranges::find(getScripts(entity), name) != getScripts(entity).end())
            return;

        if(auto* scripts = entity.get<components::Scripts>())
            scripts->names.push_back(name);
        else
            entity.add<components::Scripts>({{name}});
    }

    void InspectorView::removeScript(size_t index)
    {
        engine::Entity entity = m_selection.getEntity();
        auto* scripts = entity.get<components::Scripts>();

        if(!scripts || scripts->names != m_scripts)
            return;

        scripts->names.erase(scripts->names.begin() + static_cast<std::ptrdiff_t>(index));

        if(scripts->names.empty())
            entity.remove<components::Scripts>();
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

    PropertyList& InspectorView::addProperties(ui::Section& section)
    {
        m_lists.push_back(&section.getContent().add<PropertyList>(k_nameWidth));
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
