#include "tools/scene_tools.hpp"

#include "tools/json_convert.hpp"
#include "tools/tool_registry.hpp"

#include "editor.hpp"

#include "engine/components/light.hpp"
#include "engine/components/name.hpp"
#include "engine/components/sky.hpp"
#include "engine/components/static_mesh.hpp"
#include "engine/scene.hpp"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cctype>
#include <charconv>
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

        bool containsIgnoringCase(std::string_view text, std::string_view part)
        {
            return std::search(text.begin(), text.end(), part.begin(), part.end(), [](unsigned char a, unsigned char b)
            {
                return std::tolower(a) == std::tolower(b);
            }) != text.end();
        }

        nlohmann::json describe(engine::Entity entity)
        {
            const engine::components::Transform& transform = entity.transform();
            const math::Vec3 radians = math::eulerAngles(transform.rotation);

            nlohmann::json components = nlohmann::json::array();

            if(entity.get<engine::components::StaticMesh>())
                components.push_back("StaticMesh");

            if(entity.get<engine::components::DirectionalLight>())
                components.push_back("DirectionalLight");

            if(entity.get<engine::components::PointLight>())
                components.push_back("PointLight");

            if(entity.get<engine::components::SpotLight>())
                components.push_back("SpotLight");

            if(entity.get<engine::components::Sky>())
                components.push_back("Sky");

            return
            {
                {"id", toText(entity.getId())},
                {"name", getName(entity)},
                {"position", toJson(transform.position)},
                {"rotation", toJson(math::Vec3(math::degrees(radians.x), math::degrees(radians.y), math::degrees(radians.z)))},
                {"scale", toJson(transform.scale)},
                {"components", std::move(components)}
            };
        }

        ToolResult loadModel(Editor& editor, const nlohmann::json& arguments)
        {
            const std::string text = arguments.at("path").get<std::string>();
            const std::filesystem::path path(std::u8string(text.begin(), text.end()));

            if(!std::filesystem::is_regular_file(path))
                return ToolResult::error(std::format("File not found: {}", text));

            engine::Scene& scene = requireScene(editor);
            const uint32_t before = scene.getEntityCount();

            if(!editor.importModel(path))
                return ToolResult::error(std::format("Failed to import {}, see the editor log", text));

            return toResult({{"added_entities", scene.getEntityCount() - before}, {"entities", scene.getEntityCount()}});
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

                if(!filter.empty() && !containsIgnoringCase(name, filter))
                    return;

                if(matches++ >= offset && entities.size() < limit)
                    entities.push_back({{"id", toText(entity.getId())}, {"name", name}});
            });

            return toResult({{"matches", matches}, {"entities", std::move(entities)}});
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
            }
            else if(const auto* spot = entity.get<engine::components::SpotLight>())
            {
                result["type"] = "spot";
                result["color"] = toJson(spot->color);
                result["intensity"] = toNumber(spot->intensity);
                result["range"] = toNumber(spot->range);
                result["inner_angle"] = toNumber(math::degrees(spot->innerConeAngle));
                result["outer_angle"] = toNumber(math::degrees(spot->outerConeAngle));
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
                *point = light;
            }
            else if(auto* spot = entity.get<engine::components::SpotLight>())
            {
                engine::components::SpotLight light = *spot;
                readLight(arguments, light);
                readAngles(arguments, light);
                *spot = light;
            }
            else
            {
                return ToolResult::error("This entity has no light");
            }

            return toResult(describeLight(entity));
        }

        engine::Entity findSky(engine::Scene& scene)
        {
            engine::Entity found;

            scene.each<engine::components::Sky>([&found](engine::Entity entity, engine::components::Sky&)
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
            const engine::Entity entity = findSky(requireScene(editor));

            if(!entity.isValid())
                return ToolResult::error("The scene has no sky, sky_set adds one");

            return toResult(describeSky(entity));
        }

        ToolResult setSky(Editor& editor, const nlohmann::json& arguments)
        {
            engine::Scene& scene = requireScene(editor);
            engine::Entity entity = findSky(scene);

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
            engine::Entity entity = findSky(requireScene(editor));

            if(!entity.isValid())
                return ToolResult::error("The scene has no sky");

            entity.remove<engine::components::Sky>();

            return toResult({{"removed", toText(entity.getId())}});
        }
    } //namespace

    void addSceneTools(ToolRegistry& tools, Editor& editor)
    {
        tools.add({
            .name = "load_model",
            .description = "Import a model file (fbx) into the current scene, adding to what is already there. Blocks the editor while loading, large scenes take several seconds. Can not be undone.",
            .inputSchema = R"({
                "type": "object",
                "properties": {"path": {"type": "string", "description": "Absolute path of the model file"}},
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
            .description = "Name, transform and component list of one entity. Rotation is Euler XYZ in degrees.",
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
            .description = "Change the position, rotation or scale of an entity. Omitted parts keep their value. The user can undo it with Ctrl+Z.",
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
            .name = "light_add",
            .description = "Add a point or spot light to the current scene. These lights cast no shadows yet. In daylight (exposure 15) they are invisible: for a night look put the sun below the horizon with entity_set_transform (rotation [20, 0, 0] is 20 degrees below), or set its illuminance to 0 with light_set, and lower the exposure to about 3 with settings_set. Can not be undone.",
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
                    "outer_angle": {"type": "number", "description": "Spot only, half angle in degrees, at most 89, default 30"},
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
                    "cast_shadow": {"type": "boolean", "description": "Directional light only"},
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
            .description = "Change the sky of the current scene. Every argument is optional, numbers outside their range are clamped. Adds a Sky entity if the scene has none. The sky lights the scene and follows the directional light: a low sun gives a sunset, set exposure to about 12 then and about 8 for dusk. Returns the sky. Can not be undone.",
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
    }
} //namespace vlx::editor::tools
