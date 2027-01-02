#include "tools/scene_tools.hpp"

#include "tools/json_convert.hpp"
#include "tools/tool_registry.hpp"

#include "editor.hpp"

#include "engine/components/always_loaded.hpp"
#include "engine/components/camera.hpp"
#include "engine/components/decal.hpp"
#include "engine/components/fog.hpp"
#include "engine/components/life_span.hpp"
#include "engine/components/light.hpp"
#include "engine/components/light_probes.hpp"
#include "engine/components/name.hpp"
#include "engine/components/no_decals.hpp"
#include "engine/components/physics.hpp"
#include "engine/components/post_process_volume.hpp"
#include "engine/components/scripts.hpp"
#include "engine/components/sky.hpp"
#include "engine/components/static_mesh.hpp"
#include "engine/components/terrain.hpp"
#include "engine/components/terrain_generator.hpp"
#include "engine/components/terrain_shape.hpp"
#include "engine/components/wind.hpp"
#include "engine/scene.hpp"

#include "vellumix/core/path.hpp"
#include "vellumix/core/text.hpp"
#include "vellumix/platform/window.hpp"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <charconv>
#include <chrono>
#include <filesystem>
#include <format>
#include <stdexcept>
#include <string>
#include <string_view>

namespace vlx::editor::tools
{
    namespace
    {
        constexpr uint32_t k_defaultListLimit = 100;
        constexpr uint32_t k_maxListLimit = 1000;

        engine::Scene& requireScene(Editor& editor)
        {
            if(!editor.getScene())
                throw std::runtime_error("The editor has no scene");

            return *editor.getScene();
        }

        std::string toText(engine::EntityId id)
        {
            return std::format("{}:{}", id.index, id.generation);
        }

        engine::Entity requireEntity(Editor& editor, const nlohmann::json& arguments)
        {
            const std::string text = arguments.at("id").get<std::string>();
            const char* end = text.data() + text.size();

            engine::EntityId id;
            const auto [separator, indexError] = std::from_chars(text.data(), end, id.index);

            if(indexError == std::errc{} && separator != end && *separator == ':')
            {
                const auto [last, generationError] = std::from_chars(separator + 1, end, id.generation);
                const engine::Entity entity(&requireScene(editor), id);

                if(generationError == std::errc{} && last == end && entity.isValid())
                    return entity;
            }

            throw std::invalid_argument(std::format("No entity with id \"{}\"", text));
        }

        std::string getName(engine::Entity entity)
        {
            const auto* name = entity.get<engine::components::Name>();
            return name ? name->value : std::string();
        }

        nlohmann::json describe(engine::Entity entity)
        {
            const engine::components::Transform& transform = entity.transform();
            const math::Vec3 radians = math::eulerAngles(transform.rotation);

            nlohmann::json components = nlohmann::json::array();

            if(entity.get<engine::components::StaticMesh>())
                components.push_back("StaticMesh");

            if(entity.get<engine::components::Camera>())
                components.push_back("Camera");

            if(entity.get<engine::components::DirectionalLight>())
                components.push_back("DirectionalLight");

            if(entity.get<engine::components::PointLight>())
                components.push_back("PointLight");

            if(entity.get<engine::components::SpotLight>())
                components.push_back("SpotLight");

            if(entity.get<engine::components::Sky>())
                components.push_back("Sky");

            if(entity.get<engine::components::LightProbes>())
                components.push_back("LightProbes");

            if(entity.get<engine::components::Fog>())
                components.push_back("Fog");

            if(entity.get<engine::components::Wind>())
                components.push_back("Wind");

            if(entity.get<engine::components::Terrain>())
                components.push_back("Terrain");

            if(entity.get<engine::components::TerrainGenerator>())
                components.push_back("TerrainGenerator");

            if(entity.get<engine::components::TerrainShape>())
                components.push_back("TerrainShape");

            if(entity.get<engine::components::PostProcessVolume>())
                components.push_back("PostProcessVolume");

            if(entity.get<engine::components::Decal>())
                components.push_back("Decal");

            if(entity.get<engine::components::LifeSpan>())
                components.push_back("LifeSpan");

            if(entity.get<engine::components::RigidBody>())
                components.push_back("RigidBody");

            if(entity.get<engine::components::BoxCollider>())
                components.push_back("BoxCollider");

            if(entity.get<engine::components::SphereCollider>())
                components.push_back("SphereCollider");

            if(entity.get<engine::components::CapsuleCollider>())
                components.push_back("CapsuleCollider");

            if(entity.get<engine::components::Character>())
                components.push_back("Character");

            if(entity.get<engine::components::Scripts>())
                components.push_back("Scripts");

            if(entity.get<engine::components::AlwaysLoaded>())
                components.push_back("AlwaysLoaded");

            if(entity.get<engine::components::NoDecals>())
                components.push_back("NoDecals");

            const engine::Entity parent = entity.getParent();

            return
            {
                {"id", toText(entity.getId())},
                {"name", getName(entity)},
                {"parent", parent.isValid() ? nlohmann::json(toText(parent.getId())) : nlohmann::json(nullptr)},
                {"children", entity.getChildCount()},
                {"position", toJson(transform.position)},
                {"rotation", toJson(math::Vec3(math::degrees(radians.x), math::degrees(radians.y), math::degrees(radians.z)))},
                {"scale", toJson(transform.scale)},
                {"world_position", toJson(entity.getWorldPosition())},
                {"components", std::move(components)}
            };
        }

        ToolResult loadModel(Editor& editor, const nlohmann::json& arguments)
        {
            const std::string text = arguments.at("path").get<std::string>();
            const std::filesystem::path path = core::fromUtf8(text);

            if(!std::filesystem::is_regular_file(path))
                return ToolResult::error(std::format("File not found: {}", text));

            if(editor.isPlaying())
                return ToolResult::error("The editor is playing the scene, models can only be loaded after it stops");

            engine::Scene& scene = requireScene(editor);
            const uint32_t before = scene.getEntityCount();
            const auto start = std::chrono::steady_clock::now();

            if(!editor.importModel(path))
                return ToolResult::error(std::format("Failed to import {}, see the editor log", text));

            if(!arguments.value("wait", true))
                return toResult({{"loading", true}});

            editor.finishLoading();

            if(scene.getEntityCount() == before)
                return ToolResult::error(std::format("Failed to import {}, see the editor log", text));

            const float seconds = std::chrono::duration<float>(std::chrono::steady_clock::now() - start).count();

            return toResult({{"added_entities", scene.getEntityCount() - before}, {"entities", scene.getEntityCount()}, {"seconds", toNumber(seconds)}});
        }

        ToolResult listEntities(Editor& editor, const nlohmann::json& arguments)
        {
            const std::string filter = arguments.value("name", std::string());
            uint32_t offset = 0;
            uint32_t limit = k_defaultListLimit;

            read(arguments, "offset", offset);
            read(arguments, "limit", limit);
            limit = std::min(limit, k_maxListLimit);

            uint32_t matches = 0;
            nlohmann::json entities = nlohmann::json::array();

            requireScene(editor).eachEntity([&](engine::Entity entity)
            {
                const std::string name = getName(entity);

                if(!core::containsIgnoreCase(name, filter))
                    return;

                if(matches++ >= offset && entities.size() < limit)
                    entities.push_back({{"id", toText(entity.getId())}, {"name", name}});
            });

            return toResult({{"matches", matches}, {"entities", std::move(entities)}});
        }

        ToolResult clearScene(Editor& editor, const platform::Window& window)
        {
            requireScene(editor);

            if(editor.isPlaying())
                return ToolResult::error("The editor is playing the scene, it can only be cleared after it stops");

            if(window.isVisible() && editor.hasUnsavedWork())
                return ToolResult::error("The scene has unsaved changes and this editor is open on the user's screen, so it was not cleared. Ask the user to save it or to choose File > New Scene, or use a hidden editor of your own from editor_launch.");

            editor.clearScene();
            return listEntities(editor, nlohmann::json::object());
        }

        math::Quat readRotation(const nlohmann::json& arguments, const math::Quat& current)
        {
            math::Vec3 rotation{0.0f};

            if(!read(arguments, "rotation", rotation))
                return current;

            return math::fromEuler({math::radians(rotation.x), math::radians(rotation.y), math::radians(rotation.z)});
        }

        ToolResult setTransform(Editor& editor, const nlohmann::json& arguments)
        {
            engine::Entity entity = requireEntity(editor, arguments);
            engine::components::Transform transform = entity.transform();

            read(arguments, "position", transform.position);
            read(arguments, "scale", transform.scale);
            transform.rotation = readRotation(arguments, transform.rotation);

            editor.getHistory().set(entity, transform, "Set Transform");

            return toResult(describe(entity));
        }

        ToolResult setAlwaysLoaded(Editor& editor, const nlohmann::json& arguments)
        {
            if(editor.isPlaying())
                return ToolResult::error("The editor is playing the scene, this can only be changed after it stops");

            engine::Entity entity = requireEntity(editor, arguments);

            if(!arguments.at("always_loaded").get<bool>())
                entity.remove<engine::components::AlwaysLoaded>();
            else if(!entity.get<engine::components::AlwaysLoaded>())
                entity.add<engine::components::AlwaysLoaded>();

            return toResult(describe(entity));
        }

        template<typename Light>
        void readLight(const nlohmann::json& arguments, Light& light)
        {
            read(arguments, "color", light.color);
            read(arguments, "intensity", light.intensity);
            read(arguments, "range", light.range);

            if(light.intensity < 0.0f || light.range <= 0.0f || light.color.x < 0.0f || light.color.y < 0.0f || light.color.z < 0.0f)
                throw std::invalid_argument("color and intensity must not be negative, range must be above 0");
        }

        void readAngles(const nlohmann::json& arguments, engine::components::SpotLight& spot)
        {
            float innerAngle = math::degrees(spot.innerConeAngle);
            float outerAngle = math::degrees(spot.outerConeAngle);
            read(arguments, "inner_angle", innerAngle);
            read(arguments, "outer_angle", outerAngle);

            if(innerAngle < 0.0f || innerAngle > outerAngle || outerAngle > 89.0f)
                throw std::invalid_argument("Angles must satisfy 0 <= inner_angle <= outer_angle <= 89");

            spot.innerConeAngle = math::radians(innerAngle);
            spot.outerConeAngle = math::radians(outerAngle);
        }

        ToolResult addLight(Editor& editor, const nlohmann::json& arguments)
        {
            const std::string type = arguments.at("type").get<std::string>();

            if(type != "point" && type != "spot")
                return ToolResult::error(std::format("Unknown light type \"{}\"", type));

            engine::components::Transform transform;
            read(arguments, "position", transform.position);
            transform.rotation = readRotation(arguments, transform.rotation);

            engine::components::PointLight point;
            engine::components::SpotLight spot;
            readLight(arguments, point);
            readLight(arguments, spot);

            readAngles(arguments, spot);

            point.castShadow = arguments.value("cast_shadow", point.castShadow);
            spot.castShadow = arguments.value("cast_shadow", spot.castShadow);

            const std::string name = arguments.value("name", std::string(type == "point" ? "Point light" : "Spot light"));

            engine::Entity entity = requireScene(editor).createEntity();
            entity.transform() = transform;
            entity.add<engine::components::Name>(engine::components::Name{name});

            if(type == "point")
                entity.add<engine::components::PointLight>(point);
            else
                entity.add<engine::components::SpotLight>(spot);

            return toResult(describe(entity));
        }

        void requireColor(const math::Vec3& color)
        {
            if(color.x < 0.0f || color.y < 0.0f || color.z < 0.0f)
                throw std::invalid_argument("color must not be negative");
        }

        nlohmann::json describeLight(engine::Entity entity)
        {
            nlohmann::json result = {{"id", toText(entity.getId())}, {"name", getName(entity)}};

            if(const auto* sun = entity.get<engine::components::DirectionalLight>())
            {
                result["type"] = "directional";
                result["color"] = toJson(sun->color);
                result["illuminance"] = toNumber(sun->illuminance);
                result["cast_shadow"] = sun->castShadow;
            }
            else if(const auto* point = entity.get<engine::components::PointLight>())
            {
                result["type"] = "point";
                result["color"] = toJson(point->color);
                result["intensity"] = toNumber(point->intensity);
                result["range"] = toNumber(point->range);
                result["cast_shadow"] = point->castShadow;
            }
            else if(const auto* spot = entity.get<engine::components::SpotLight>())
            {
                result["type"] = "spot";
                result["color"] = toJson(spot->color);
                result["intensity"] = toNumber(spot->intensity);
                result["range"] = toNumber(spot->range);
                result["inner_angle"] = toNumber(math::degrees(spot->innerConeAngle));
                result["outer_angle"] = toNumber(math::degrees(spot->outerConeAngle));
                result["cast_shadow"] = spot->castShadow;
            }

            return result;
        }

        ToolResult setLight(Editor& editor, const nlohmann::json& arguments)
        {
            engine::Entity entity = requireEntity(editor, arguments);

            if(auto* sun = entity.get<engine::components::DirectionalLight>())
            {
                engine::components::DirectionalLight light = *sun;
                read(arguments, "color", light.color);
                read(arguments, "illuminance", light.illuminance);
                light.castShadow = arguments.value("cast_shadow", light.castShadow);
                requireColor(light.color);

                if(light.illuminance < 0.0f)
                    return ToolResult::error("illuminance must not be negative");

                *sun = light;
            }
            else if(auto* point = entity.get<engine::components::PointLight>())
            {
                engine::components::PointLight light = *point;
                readLight(arguments, light);
                light.castShadow = arguments.value("cast_shadow", light.castShadow);
                *point = light;
            }
            else if(auto* spot = entity.get<engine::components::SpotLight>())
            {
                engine::components::SpotLight light = *spot;
                readLight(arguments, light);
                readAngles(arguments, light);
                light.castShadow = arguments.value("cast_shadow", light.castShadow);
                *spot = light;
            }
            else
            {
                return ToolResult::error("This entity has no light");
            }

            return toResult(describeLight(entity));
        }

        template<typename Component>
        engine::Entity findFirst(engine::Scene& scene)
        {
            engine::Entity found;

            scene.each<Component>([&found](engine::Entity entity, Component&)
            {
                if(!found.isValid())
                    found = entity;
            });

            return found;
        }

        void readClamped(const nlohmann::json& arguments, const char* key, float minimum, float maximum, float& value)
        {
            if(read(arguments, key, value))
                value = std::clamp(value, minimum, maximum);
        }

        nlohmann::json describeSky(engine::Entity entity)
        {
            const engine::components::Sky& sky = *entity.get<engine::components::Sky>();

            return
            {
                {"id", toText(entity.getId())},
                {"haze", toNumber(sky.haze)},
                {"ground_color", toJson(sky.groundColor)},
                {"sun_disk_size", toNumber(sky.sunDiskSize)},
                {"cloud_coverage", toNumber(sky.cloudCoverage)},
                {"cloud_density", toNumber(sky.cloudDensity)},
                {"cloud_altitude", toNumber(sky.cloudAltitude)},
                {"high_clouds", toNumber(sky.highClouds)},
                {"wind_direction", toNumber(sky.windDirection)},
                {"wind_speed", toNumber(sky.windSpeed)}
            };
        }

        ToolResult getSky(Editor& editor)
        {
            const engine::Entity entity = findFirst<engine::components::Sky>(requireScene(editor));

            if(!entity.isValid())
                return ToolResult::error("The scene has no sky, sky_set adds one");

            return toResult(describeSky(entity));
        }

        ToolResult setSky(Editor& editor, const nlohmann::json& arguments)
        {
            engine::Scene& scene = requireScene(editor);
            engine::Entity entity = findFirst<engine::components::Sky>(scene);

            engine::components::Sky sky = entity.isValid() ? *entity.get<engine::components::Sky>() : engine::components::Sky{};

            readClamped(arguments, "haze", 0.0f, 20.0f, sky.haze);
            read(arguments, "ground_color", sky.groundColor);
            readClamped(arguments, "sun_disk_size", 0.05f, 20.0f, sky.sunDiskSize);
            readClamped(arguments, "cloud_coverage", 0.0f, 1.0f, sky.cloudCoverage);
            readClamped(arguments, "cloud_density", 0.0f, 4.0f, sky.cloudDensity);
            readClamped(arguments, "cloud_altitude", 200.0f, 6000.0f, sky.cloudAltitude);
            readClamped(arguments, "high_clouds", 0.0f, 1.0f, sky.highClouds);
            readClamped(arguments, "wind_direction", -360.0f, 360.0f, sky.windDirection);
            readClamped(arguments, "wind_speed", 0.0f, 200.0f, sky.windSpeed);

            sky.groundColor = math::min(math::max(sky.groundColor, math::Vec3(0.0f)), math::Vec3(1.0f));

            if(!entity.isValid())
            {
                entity = scene.createEntity();
                entity.add<engine::components::Name>(engine::components::Name{"Sky"});
                entity.add<engine::components::Sky>(sky);
            }
            else
            {
                *entity.get<engine::components::Sky>() = sky;
            }

            return toResult(describeSky(entity));
        }

        ToolResult removeSky(Editor& editor)
        {
            engine::Entity entity = findFirst<engine::components::Sky>(requireScene(editor));

            if(!entity.isValid())
                return ToolResult::error("The scene has no sky");

            entity.remove<engine::components::Sky>();

            return toResult({{"removed", toText(entity.getId())}});
        }

        nlohmann::json describeLightProbes(engine::Entity entity)
        {
            const engine::components::LightProbes& probes = *entity.get<engine::components::LightProbes>();

            return
            {
                {"id", toText(entity.getId())},
                {"spacing", toNumber(probes.spacing)},
                {"detail", probes.detail},
                {"bounce_strength", toNumber(probes.bounceStrength)},
                {"glow", toNumber(probes.glowStrength)},
                {"leak_protection", toNumber(probes.leakProtection)},
                {"reaction_speed", toNumber(probes.reactionSpeed)}
            };
        }

        ToolResult getLightProbes(Editor& editor)
        {
            const engine::Entity entity = findFirst<engine::components::LightProbes>(requireScene(editor));

            if(!entity.isValid())
                return ToolResult::error("The scene has no light probes, light_probes_set adds them");

            return toResult(describeLightProbes(entity));
        }

        ToolResult setLightProbes(Editor& editor, const nlohmann::json& arguments)
        {
            engine::Scene& scene = requireScene(editor);
            engine::Entity entity = findFirst<engine::components::LightProbes>(scene);

            engine::components::LightProbes probes = entity.isValid() ? *entity.get<engine::components::LightProbes>() : engine::components::LightProbes{};

            readClamped(arguments, "spacing", 0.25f, 8.0f, probes.spacing);
            read(arguments, "detail", probes.detail);
            readClamped(arguments, "bounce_strength", 0.0f, 4.0f, probes.bounceStrength);
            readClamped(arguments, "glow", 0.0f, 4.0f, probes.glowStrength);
            readClamped(arguments, "leak_protection", 0.0f, 1.0f, probes.leakProtection);
            readClamped(arguments, "reaction_speed", 0.1f, 60.0f, probes.reactionSpeed);

            if(probes.detail != 8 && probes.detail != 16 && probes.detail != 32)
                return ToolResult::error("detail must be 8, 16 or 32");

            if(!entity.isValid())
            {
                entity = scene.createEntity();
                entity.add<engine::components::Name>(engine::components::Name{"Light Probes"});
                entity.add<engine::components::LightProbes>(probes);
            }
            else
            {
                *entity.get<engine::components::LightProbes>() = probes;
            }

            return toResult(describeLightProbes(entity));
        }

        ToolResult removeLightProbes(Editor& editor)
        {
            engine::Entity entity = findFirst<engine::components::LightProbes>(requireScene(editor));

            if(!entity.isValid())
                return ToolResult::error("The scene has no light probes");

            entity.remove<engine::components::LightProbes>();

            return toResult({{"removed", toText(entity.getId())}});
        }

        ToolResult fillLightProbes(Editor& editor, const nlohmann::json& arguments)
        {
            LightProbeFill& fill = editor.getLightProbeFill();

            if(arguments.value("stop", false))
            {
                fill.stop();
                return toResult(toJson(fill.getStatus()));
            }

            if(!findFirst<engine::components::LightProbes>(requireScene(editor)).isValid())
                return ToolResult::error("The scene has no light probes, light_probes_set adds them");

            if(const std::string obstacle = fill.findObstacle(); !obstacle.empty())
                return ToolResult::error(obstacle);

            if(!fill.isFilling())
                fill.start();

            return toResult(toJson(fill.getStatus()));
        }

        nlohmann::json describeFog(engine::Entity entity)
        {
            const engine::components::Fog& fog = *entity.get<engine::components::Fog>();

            return
            {
                {"id", toText(entity.getId())},
                {"color", toJson(fog.color)},
                {"density", toNumber(fog.density)},
                {"height", toNumber(fog.height)},
                {"fade", toNumber(fog.fade)},
                {"sun_glow", toNumber(fog.sunGlow)}
            };
        }

        ToolResult getFog(Editor& editor)
        {
            const engine::Entity entity = findFirst<engine::components::Fog>(requireScene(editor));

            if(!entity.isValid())
                return ToolResult::error("The scene has no fog, fog_set adds it");

            return toResult(describeFog(entity));
        }

        ToolResult setFog(Editor& editor, const nlohmann::json& arguments)
        {
            engine::Scene& scene = requireScene(editor);
            engine::Entity entity = findFirst<engine::components::Fog>(scene);

            engine::components::Fog fog = entity.isValid() ? *entity.get<engine::components::Fog>() : engine::components::Fog{};

            read(arguments, "color", fog.color);
            readClamped(arguments, "density", 0.0f, 10.0f, fog.density);
            readClamped(arguments, "height", -10000.0f, 10000.0f, fog.height);
            readClamped(arguments, "fade", 0.01f, 10000.0f, fog.fade);
            readClamped(arguments, "sun_glow", 0.0f, 0.95f, fog.sunGlow);

            fog.color = math::min(math::max(fog.color, math::Vec3(0.0f)), math::Vec3(1.0f));

            if(!entity.isValid())
            {
                entity = scene.createEntity();
                entity.add<engine::components::Name>(engine::components::Name{"Fog"});
                entity.add<engine::components::Fog>(fog);
            }
            else
            {
                *entity.get<engine::components::Fog>() = fog;
            }

            return toResult(describeFog(entity));
        }

        ToolResult removeFog(Editor& editor)
        {
            engine::Entity entity = findFirst<engine::components::Fog>(requireScene(editor));

            if(!entity.isValid())
                return ToolResult::error("The scene has no fog");

            entity.remove<engine::components::Fog>();

            return toResult({{"removed", toText(entity.getId())}});
        }

        nlohmann::json describeWind(engine::Entity entity)
        {
            const engine::components::Wind& wind = *entity.get<engine::components::Wind>();

            return
            {
                {"id", toText(entity.getId())},
                {"direction", toNumber(wind.direction)},
                {"strength", toNumber(wind.strength)},
                {"gusts", toNumber(wind.gusts)}
            };
        }

        ToolResult getWind(Editor& editor)
        {
            const engine::Entity entity = findFirst<engine::components::Wind>(requireScene(editor));

            if(!entity.isValid())
                return ToolResult::error("The scene has no wind, wind_set adds it");

            return toResult(describeWind(entity));
        }

        ToolResult setWind(Editor& editor, const nlohmann::json& arguments)
        {
            engine::Scene& scene = requireScene(editor);
            engine::Entity entity = findFirst<engine::components::Wind>(scene);

            engine::components::Wind wind = entity.isValid() ? *entity.get<engine::components::Wind>() : engine::components::Wind{};

            readClamped(arguments, "direction", -360.0f, 360.0f, wind.direction);
            readClamped(arguments, "strength", 0.0f, 60.0f, wind.strength);
            readClamped(arguments, "gusts", 0.0f, 1.0f, wind.gusts);

            if(!entity.isValid())
            {
                entity = scene.createEntity();
                entity.add<engine::components::Name>(engine::components::Name{"Wind"});
                entity.add<engine::components::Wind>(wind);
            }
            else
            {
                *entity.get<engine::components::Wind>() = wind;
            }

            return toResult(describeWind(entity));
        }

        ToolResult removeWind(Editor& editor)
        {
            engine::Entity entity = findFirst<engine::components::Wind>(requireScene(editor));

            if(!entity.isValid())
                return ToolResult::error("The scene has no wind");

            entity.remove<engine::components::Wind>();

            return toResult({{"removed", toText(entity.getId())}});
        }
    } //namespace

    void addSceneTools(ToolRegistry& tools, Editor& editor, const platform::Window& window)
    {
        tools.add({
            .name = "scene_clear",
            .description = "Replace the scene by a new one with only a sun and a sky, like a freshly started editor, and free the memory of every loaded model. Use it to test one model after another without restarting. Camera, settings and viewport size stay. Clears the undo history and can not be undone. Refused while an editor on the user's screen has unsaved changes. Returns the entities of the new scene.",
            .inputSchema = R"({"type":"object","properties":{}})",
            .run = [&](const nlohmann::json&)
            {
                return clearScene(editor, window);
            }
        });

        tools.add({
            .name = "load_model",
            .description = "Import a model file (fbx) into the current scene, adding to what is already there. A model with several objects gets one parent entity named after the file. Blocks the editor while loading, large scenes take several seconds. Can not be undone.",
            .inputSchema = R"({
                "type": "object",
                "properties": {
                    "path": {"type": "string", "description": "Absolute path of the model file"},
                    "wait": {"type": "boolean", "description": "Default true. False loads like the user's import: the editor keeps drawing, the tool returns at once, and the next tool call waits until everything is loaded. The log then says how long loading took and how long the longest frame was"}
                },
                "required": ["path"]
            })",
            .run = [&](const nlohmann::json& arguments)
            {
                return loadModel(editor, arguments);
            }
        });

        tools.add({
            .name = "entity_list",
            .description = "List entities of the current scene with their ids. Large scenes have thousands: filter by name or page with offset and limit.",
            .inputSchema = R"({
                "type": "object",
                "properties": {
                    "name": {"type": "string", "description": "Only entities whose name contains this text, ignoring case"},
                    "offset": {"type": "integer", "minimum": 0, "description": "Matches to skip, default 0"},
                    "limit": {"type": "integer", "minimum": 1, "maximum": 1000, "description": "Most entities to return, default 100"}
                }
            })",
            .run = [&](const nlohmann::json& arguments)
            {
                return listEntities(editor, arguments);
            }
        });

        tools.add({
            .name = "entity_get",
            .description = "Name, parent, transform and component list of one entity. Position, rotation and scale are relative to the parent, world_position is not. Rotation is Euler XYZ in degrees.",
            .inputSchema = R"({
                "type": "object",
                "properties": {"id": {"type": "string", "description": "Entity id from entity_list"}},
                "required": ["id"]
            })",
            .run = [&](const nlohmann::json& arguments)
            {
                return toResult(describe(requireEntity(editor, arguments)));
            }
        });

        tools.add({
            .name = "entity_set_transform",
            .description = "Change the position, rotation or scale of an entity, relative to its parent if it has one. Children move with it. Omitted parts keep their value. The user can undo it with Ctrl+Z.",
            .inputSchema = R"({
                "type": "object",
                "properties": {
                    "id": {"type": "string", "description": "Entity id from entity_list"},
                    "position": {"type": "array", "items": {"type": "number"}, "minItems": 3, "maxItems": 3, "description": "Metres"},
                    "rotation": {"type": "array", "items": {"type": "number"}, "minItems": 3, "maxItems": 3, "description": "Euler XYZ in degrees"},
                    "scale": {"type": "array", "items": {"type": "number"}, "minItems": 3, "maxItems": 3}
                },
                "required": ["id"]
            })",
            .run = [&](const nlohmann::json& arguments)
            {
                return setTransform(editor, arguments);
            }
        });

        tools.add({
            .name = "entity_set_always_loaded",
            .description = "Switch the check box \"Always loaded\" of an entity. Off, the entity belongs to the 128 m cell of the world where it stands and is loaded and unloaded with it, see world_get. On, it and its children are always there, wherever the camera is: for a game manager or a tower that is seen from everywhere. Cameras, sun, sky, fog, wind and light probes are always loaded without it. Returns the entity. Refused while the scene is played. Can not be undone.",
            .inputSchema = R"({
                "type": "object",
                "properties": {
                    "id": {"type": "string", "description": "Entity id from entity_list"},
                    "always_loaded": {"type": "boolean"}
                },
                "required": ["id", "always_loaded"]
            })",
            .run = [&](const nlohmann::json& arguments)
            {
                return setAlwaysLoaded(editor, arguments);
            }
        });

        tools.add({
            .name = "light_add",
            .description = "Add a point or spot light to the current scene. Spots cast shadows by default, point lights only when cast_shadow is true. In daylight they are invisible: for a night look put the sun below the horizon with entity_set_transform (rotation [20, 0, 0] is 20 degrees below), or set its illuminance to 0 with light_set. Auto exposure then adapts, without it lower the exposure to about 3 with settings_set. Can not be undone.",
            .inputSchema = R"({
                "type": "object",
                "properties": {
                    "type": {"type": "string", "enum": ["point", "spot"]},
                    "position": {"type": "array", "items": {"type": "number"}, "minItems": 3, "maxItems": 3, "description": "Metres"},
                    "rotation": {"type": "array", "items": {"type": "number"}, "minItems": 3, "maxItems": 3, "description": "Euler XYZ in degrees. A spot shines along its -Z, [-90, 0, 0] is straight down"},
                    "color": {"type": "array", "items": {"type": "number"}, "minItems": 3, "maxItems": 3, "description": "Linear RGB, default white"},
                    "intensity": {"type": "number", "minimum": 0, "description": "Candela, default 64"},
                    "range": {"type": "number", "description": "Metres, default 10. The light reaches zero here"},
                    "inner_angle": {"type": "number", "description": "Spot only, half angle in degrees, default 20"},
                    "outer_angle": {"type": "number", "description": "Spot only, half angle in degrees, at most 89, default 30. Shadows get blurry above about 60"},
                    "cast_shadow": {"type": "boolean", "description": "Default true for a spot, false for a point light. 32 shadow tiles are shared by all lights: a spot takes 1, a point light 6"},
                    "name": {"type": "string"}
                },
                "required": ["type", "position"]
            })",
            .run = [&](const nlohmann::json& arguments)
            {
                return addLight(editor, arguments);
            }
        });

        tools.add({
            .name = "light_set",
            .description = "Change a light that exists. Omitted fields keep their value. Returns the light. The directional light is the sun: it shines along its -Z, so turn it with entity_set_transform, rotation [-90, 0, 0] is noon, [-5, 180, 0] is a sun 5 degrees above the horizon in the -Z direction, a positive X angle puts it below the horizon. With a Sky in the scene its illuminance is the sunlight above the air, and the air dims and reddens it when the sun is low. Can not be undone.",
            .inputSchema = R"({
                "type": "object",
                "properties": {
                    "id": {"type": "string", "description": "Entity id from entity_list"},
                    "color": {"type": "array", "items": {"type": "number"}, "minItems": 3, "maxItems": 3, "description": "Linear RGB"},
                    "illuminance": {"type": "number", "minimum": 0, "description": "Directional light only, lux. Direct sun about 100000"},
                    "cast_shadow": {"type": "boolean"},
                    "intensity": {"type": "number", "minimum": 0, "description": "Point and spot only, candela"},
                    "range": {"type": "number", "description": "Point and spot only, metres, above 0"},
                    "inner_angle": {"type": "number", "description": "Spot only, half angle in degrees"},
                    "outer_angle": {"type": "number", "description": "Spot only, half angle in degrees, at most 89"}
                },
                "required": ["id"]
            })",
            .run = [&](const nlohmann::json& arguments)
            {
                return setLight(editor, arguments);
            }
        });

        tools.add({
            .name = "sky_get",
            .description = "The sky of the current scene: air, sun disk and clouds. The sun itself is the directional light, see light_set.",
            .inputSchema = R"({"type":"object","properties":{}})",
            .run = [&](const nlohmann::json&)
            {
                return getSky(editor);
            }
        });

        tools.add({
            .name = "sky_set",
            .description = "Change the sky of the current scene. Every argument is optional, numbers outside their range are clamped. Adds a Sky entity if the scene has none. The sky lights the scene and follows the directional light: a low sun gives a sunset. Without auto exposure set exposure to about 12 then and about 8 for dusk. Returns the sky. Can not be undone.",
            .inputSchema = R"({
                "type": "object",
                "properties": {
                    "haze": {"type": "number", "minimum": 0, "maximum": 20, "description": "Dust and moisture in the air. Clear day 1, hazy 4, 0 is pure blue air"},
                    "ground_color": {"type": "array", "items": {"type": "number"}, "minItems": 3, "maxItems": 3, "description": "Linear RGB 0..1, average colour of the land far away"},
                    "sun_disk_size": {"type": "number", "minimum": 0.05, "maximum": 20, "description": "Diameter of the sun disk in degrees, the real sun is 0.545"},
                    "cloud_coverage": {"type": "number", "minimum": 0, "maximum": 1, "description": "Low clouds: 0 none, 0.4 scattered, 1 overcast"},
                    "cloud_density": {"type": "number", "minimum": 0, "maximum": 4, "description": "Default 1"},
                    "cloud_altitude": {"type": "number", "minimum": 200, "maximum": 6000, "description": "Bottom of the low clouds in metres, default 1500"},
                    "high_clouds": {"type": "number", "minimum": 0, "maximum": 1, "description": "Thin cirrus at 9 km"},
                    "wind_direction": {"type": "number", "minimum": -360, "maximum": 360, "description": "Degrees, where the clouds move to: 0 is +X, 90 is +Z"},
                    "wind_speed": {"type": "number", "minimum": 0, "maximum": 200, "description": "Metres per second"}
                }
            })",
            .run = [&](const nlohmann::json& arguments)
            {
                return setSky(editor, arguments);
            }
        });

        tools.add({
            .name = "sky_remove",
            .description = "Remove the Sky component from the current scene. The scene goes back to a plain background and the even ambient light of settings_set. Can not be undone.",
            .inputSchema = R"({"type":"object","properties":{}})",
            .run = [&](const nlohmann::json&)
            {
                return removeSky(editor);
            }
        });

        tools.add({
            .name = "light_probes_get",
            .description = "The light probes of the current scene. What they may cost, such as area, looks per frame and memory, is in settings_get.",
            .inputSchema = R"({"type":"object","properties":{}})",
            .run = [&](const nlohmann::json&)
            {
                return getLightProbes(editor);
            }
        });

        tools.add({
            .name = "light_probes_set",
            .description = "Change the light probes of the current scene, a grid of points around the camera that measures the light at each place: sky through windows, and sun, lamps and glow bouncing off walls. Every argument is optional, numbers outside their range are clamped. Adds a Light Probes entity if the scene has none, that turns them on. They fill over some seconds, editor_status shows how many are ready. A new spacing or detail starts all of them again. Returns the light probes. Can not be undone.",
            .inputSchema = R"({
                "type": "object",
                "properties": {
                    "spacing": {"type": "number", "minimum": 0.25, "maximum": 8, "description": "Metres between probes, default 1. Walls thinner than this can leak light"},
                    "detail": {"type": "integer", "enum": [8, 16, 32], "description": "Pixels per side of each of the six pictures a probe takes, default 16"},
                    "bounce_strength": {"type": "number", "minimum": 0, "maximum": 4, "description": "How much light a surface gives on. 1 is physically right and the default, 0 leaves only sky light"},
                    "glow": {"type": "number", "minimum": 0, "maximum": 4, "description": "How much light glowing materials give to the room. Default 1, 0 means they light nothing"},
                    "leak_protection": {"type": "number", "minimum": 0, "maximum": 1, "description": "How strongly a probe behind a wall is ignored. Default 1"},
                    "reaction_speed": {"type": "number", "minimum": 0.1, "maximum": 60, "description": "How fast probe light follows a change, default 4. Higher is faster"}
                }
            })",
            .run = [&](const nlohmann::json& arguments)
            {
                return setLightProbes(editor, arguments);
            }
        });

        tools.add({
            .name = "light_probes_remove",
            .description = "Remove the Light Probes component from the current scene. The sky then lights every place evenly, indoors too. Can not be undone.",
            .inputSchema = R"({"type":"object","properties":{}})",
            .run = [&](const nlohmann::json&)
            {
                return removeLightProbes(editor);
            }
        });

        tools.add({
            .name = "light_probes_fill",
            .description = "Start the button \"Fill Whole Scene\" of the Light Probes: takes the pictures of every place next to a surface, starting at the camera, through every opening, then closed rooms. After that it calculates the light of all these places (state lighting), the picture in the viewport stands still while it does. Returns at once: frames_wait with until_ready waits for the end, a big scene can need several minutes, and probe_fill in editor_status tells how far it is. Places that are already remembered or saved are kept. A scene with a file writes the pictures and the light to the project's cache folder while it fills, so it can have any size. A scene without a file has to fit into memory: memory_full means that the setting probe_picture_memory is too small for it. disk_full means that the files could not be written, 5 GB of the disk always stay free.",
            .inputSchema = R"({
                "type": "object",
                "properties": {
                    "stop": {"type": "boolean", "description": "true ends a running fill and keeps what it has, default false"}
                }
            })",
            .run = [&](const nlohmann::json& arguments)
            {
                return fillLightProbes(editor, arguments);
            }
        });

        tools.add({
            .name = "fog_get",
            .description = "The fog of the current scene. The haze of the air far away is part of the sky, see sky_get.",
            .inputSchema = R"({"type":"object","properties":{}})",
            .run = [&](const nlohmann::json&)
            {
                return getFog(editor);
            }
        });

        tools.add({
            .name = "fog_set",
            .description = "Change the fog of the current scene: even fog, or mist that lies on the ground. Every argument is optional, numbers outside their range are clamped. Adds a Fog entity if the scene has none, that turns it on. Sun, sky, spot and point lights light the fog. Things that block the sun or a lamp with cast_shadow cut rays into the fog, up to 64 m from the camera, wait 60 frames after a jump of the camera or a change of a lamp until they are smooth. A lamp without cast_shadow also lights the fog behind walls. Closed rooms get dark fog only with light probes in the scene (light_probes_set), without them the sky lights the fog everywhere. Only the Lit view with a perspective camera shows it. Returns the fog. Can not be undone.",
            .inputSchema = R"({
                "type": "object",
                "properties": {
                    "density": {"type": "number", "minimum": 0, "maximum": 10, "description": "Thickness per metre, default 0.02: things disappear after about 200 m. Twice as much is half as far, 0 is no fog"},
                    "height": {"type": "number", "minimum": -10000, "maximum": 10000, "description": "World height in metres, default 0. Full density below it, thinner above"},
                    "fade": {"type": "number", "minimum": 0.01, "maximum": 10000, "description": "Metres above the height where a third of the density is left, default 10. About 1 is mist on the ground"},
                    "sun_glow": {"type": "number", "minimum": 0, "maximum": 0.95, "description": "How strongly the fog glows around the sun and lamps, default 0.5. 0 is equally bright on all sides"},
                    "color": {"type": "array", "items": {"type": "number"}, "minItems": 3, "maxItems": 3, "description": "Linear RGB 0..1, default white"}
                }
            })",
            .run = [&](const nlohmann::json& arguments)
            {
                return setFog(editor, arguments);
            }
        });

        tools.add({
            .name = "fog_remove",
            .description = "Remove the Fog component from the current scene. Can not be undone.",
            .inputSchema = R"({"type":"object","properties":{}})",
            .run = [&](const nlohmann::json&)
            {
                return removeFog(editor);
            }
        });

        tools.add({
            .name = "wind_get",
            .description = "The wind of the current scene that bends plants. The wind that moves the clouds is part of the sky, see sky_get.",
            .inputSchema = R"({"type":"object","properties":{}})",
            .run = [&](const nlohmann::json&)
            {
                return getWind(editor);
            }
        });

        tools.add({
            .name = "wind_set",
            .description = "Change the wind of the current scene. Every argument is optional, numbers outside their range are clamped. Adds a Wind entity if the scene has none, that turns it on. Only meshes with a sway above 0 bend and only materials with a flutter above 0 tremble: both are settings in the model's .vlxmeta file (\"meshes\": {\"<mesh name>\": {\"sway\": 0..1}}, \"materials\": {\"<material name>\": {\"flutter\": 0..1}}), read when the model loads. Plants bend from the bottom of their bounding box. Shadows move along, wind_shadow_quality in the settings says how often those of lamps and of the sun in the fog are drawn again. Light probes see plants as standing still. Plants stand differently in every frame, also after a new editor start, so remove the wind before comparing the pictures of two builds. Returns the wind. Can not be undone.",
            .inputSchema = R"({
                "type": "object",
                "properties": {
                    "direction": {"type": "number", "minimum": -360, "maximum": 360, "description": "Degrees, where the wind blows to: 0 is +X, 90 is +Z. Default 30"},
                    "strength": {"type": "number", "minimum": 0, "maximum": 60, "description": "Metres per second, default 4. About 2 is a light breeze, 8 fresh wind, 20 a storm, 0 is no wind"},
                    "gusts": {"type": "number", "minimum": 0, "maximum": 1, "description": "Waves of strong and weak wind that travel through the scene, default 0.5. 0 is the same wind everywhere, 1 goes from nearly calm to nearly twice the strength"}
                }
            })",
            .run = [&](const nlohmann::json& arguments)
            {
                return setWind(editor, arguments);
            }
        });

        tools.add({
            .name = "wind_remove",
            .description = "Remove the Wind component from the current scene. All plants stand still again. Can not be undone.",
            .inputSchema = R"({"type":"object","properties":{}})",
            .run = [&](const nlohmann::json&)
            {
                return removeWind(editor);
            }
        });
    }
} //namespace vlx::editor::tools
