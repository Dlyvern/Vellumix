#include "object_json.hpp"

#include "assets/asset_json.hpp"
#include "json_number.hpp"

#include "engine/components/always_loaded.hpp"
#include "engine/components/camera.hpp"
#include "engine/components/decal.hpp"
#include "engine/components/fog.hpp"
#include "engine/components/life_span.hpp"
#include "engine/components/light.hpp"
#include "engine/components/light_probes.hpp"
#include "engine/components/missing_mesh.hpp"
#include "engine/components/name.hpp"
#include "engine/components/no_decals.hpp"
#include "engine/components/own_materials.hpp"
#include "engine/components/physics.hpp"
#include "engine/components/post_process_volume.hpp"
#include "engine/components/scripts.hpp"
#include "engine/components/sky.hpp"
#include "engine/components/static_mesh.hpp"
#include "engine/components/terrain.hpp"
#include "engine/components/terrain_generator.hpp"
#include "engine/components/terrain_shape.hpp"
#include "engine/components/wind.hpp"

#include <array>
#include <filesystem>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>

namespace vlx::engine
{
    static constexpr std::array<std::pair<Primitive, std::string_view>, 2> k_primitiveNames{{
        {Primitive::Cube, "cube"},
        {Primitive::Sphere, "sphere"}
    }};

    static std::string_view getPrimitiveName(Primitive primitive)
    {
        for(const auto& [value, name] : k_primitiveNames)
        {
            if(value == primitive)
                return name;
        }

        return {};
    }

    static Primitive findPrimitive(std::string_view text)
    {
        for(const auto& [value, name] : k_primitiveNames)
        {
            if(name == text)
                return value;
        }

        throw std::invalid_argument("unknown primitive " + std::string(text));
    }

    static nlohmann::json toJson(const math::Vec3& value)
    {
        return nlohmann::json::array({toNumber(value.x), toNumber(value.y), toNumber(value.z)});
    }

    static nlohmann::json toJson(const math::Quat& value)
    {
        return nlohmann::json::array({toNumber(value.x), toNumber(value.y), toNumber(value.z), toNumber(value.w)});
    }

    template<typename T>
    static void read(const nlohmann::json& json, const char* key, T& value)
    {
        if(const auto found = json.find(key); found != json.end())
            found->get_to(value);
    }

    static void read(const nlohmann::json& json, const char* key, math::Vec3& value)
    {
        if(const auto found = json.find(key); found != json.end())
        {
            const auto numbers = found->get<std::array<float, 3>>();
            value = {numbers[0], numbers[1], numbers[2]};
        }
    }

    static void read(const nlohmann::json& json, const char* key, math::Quat& value)
    {
        if(const auto found = json.find(key); found != json.end())
        {
            const auto numbers = found->get<std::array<float, 4>>();
            value = math::Quat(numbers[3], numbers[0], numbers[1], numbers[2]);
        }
    }

    static nlohmann::json toJson(const components::Transform& transform)
    {
        return {{"position", toJson(transform.position)}, {"rotation", toJson(transform.rotation)}, {"scale", toJson(transform.scale)}};
    }

    static void fromJson(const nlohmann::json& json, components::Transform& transform)
    {
        read(json, "position", transform.position);
        read(json, "rotation", transform.rotation);
        read(json, "scale", transform.scale);
    }

    static nlohmann::json toJson(const components::Camera& camera)
    {
        return {{"fieldOfView", toNumber(camera.fieldOfView)}, {"nearPlane", toNumber(camera.nearPlane)}, {"farPlane", toNumber(camera.farPlane)}};
    }

    static void fromJson(const nlohmann::json& json, components::Camera& camera)
    {
        read(json, "fieldOfView", camera.fieldOfView);
        read(json, "nearPlane", camera.nearPlane);
        read(json, "farPlane", camera.farPlane);
    }

    static nlohmann::json toJson(const components::DirectionalLight& light)
    {
        return {{"color", toJson(light.color)}, {"illuminance", toNumber(light.illuminance)}, {"castShadow", light.castShadow}};
    }

    static void fromJson(const nlohmann::json& json, components::DirectionalLight& light)
    {
        read(json, "color", light.color);
        read(json, "illuminance", light.illuminance);
        read(json, "castShadow", light.castShadow);
    }

    static nlohmann::json toJson(const components::PointLight& light)
    {
        return {{"color", toJson(light.color)}, {"intensity", toNumber(light.intensity)}, {"range", toNumber(light.range)}, {"castShadow", light.castShadow}};
    }

    static void fromJson(const nlohmann::json& json, components::PointLight& light)
    {
        read(json, "color", light.color);
        read(json, "intensity", light.intensity);
        read(json, "range", light.range);
        read(json, "castShadow", light.castShadow);
    }

    static nlohmann::json toJson(const components::SpotLight& light)
    {
        return {{"color", toJson(light.color)}, {"intensity", toNumber(light.intensity)}, {"range", toNumber(light.range)},
            {"innerConeAngle", toNumber(light.innerConeAngle)}, {"outerConeAngle", toNumber(light.outerConeAngle)}, {"castShadow", light.castShadow}};
    }

    static void fromJson(const nlohmann::json& json, components::SpotLight& light)
    {
        read(json, "color", light.color);
        read(json, "intensity", light.intensity);
        read(json, "range", light.range);
        read(json, "innerConeAngle", light.innerConeAngle);
        read(json, "outerConeAngle", light.outerConeAngle);
        read(json, "castShadow", light.castShadow);
    }

    static nlohmann::json toJson(const components::Sky& sky)
    {
        return {{"haze", toNumber(sky.haze)}, {"groundColor", toJson(sky.groundColor)}, {"sunDiskSize", toNumber(sky.sunDiskSize)},
            {"cloudCoverage", toNumber(sky.cloudCoverage)}, {"cloudDensity", toNumber(sky.cloudDensity)}, {"cloudAltitude", toNumber(sky.cloudAltitude)},
            {"highClouds", toNumber(sky.highClouds)}, {"windDirection", toNumber(sky.windDirection)}, {"windSpeed", toNumber(sky.windSpeed)}};
    }

    static void fromJson(const nlohmann::json& json, components::Sky& sky)
    {
        read(json, "haze", sky.haze);
        read(json, "groundColor", sky.groundColor);
        read(json, "sunDiskSize", sky.sunDiskSize);
        read(json, "cloudCoverage", sky.cloudCoverage);
        read(json, "cloudDensity", sky.cloudDensity);
        read(json, "cloudAltitude", sky.cloudAltitude);
        read(json, "highClouds", sky.highClouds);
        read(json, "windDirection", sky.windDirection);
        read(json, "windSpeed", sky.windSpeed);
    }

    static nlohmann::json toJson(const components::LightProbes& probes)
    {
        return {{"spacing", toNumber(probes.spacing)}, {"detail", probes.detail}, {"bounceStrength", toNumber(probes.bounceStrength)},
            {"glowStrength", toNumber(probes.glowStrength)}, {"leakProtection", toNumber(probes.leakProtection)}, {"reactionSpeed", toNumber(probes.reactionSpeed)}};
    }

    static void fromJson(const nlohmann::json& json, components::LightProbes& probes)
    {
        read(json, "spacing", probes.spacing);
        read(json, "detail", probes.detail);
        read(json, "bounceStrength", probes.bounceStrength);
        read(json, "glowStrength", probes.glowStrength);
        read(json, "leakProtection", probes.leakProtection);
        read(json, "reactionSpeed", probes.reactionSpeed);
    }

    static nlohmann::json toJson(const components::Fog& fog)
    {
        return {{"color", toJson(fog.color)}, {"density", toNumber(fog.density)}, {"height", toNumber(fog.height)},
            {"fade", toNumber(fog.fade)}, {"sunGlow", toNumber(fog.sunGlow)}};
    }

    static void fromJson(const nlohmann::json& json, components::Fog& fog)
    {
        read(json, "color", fog.color);
        read(json, "density", fog.density);
        read(json, "height", fog.height);
        read(json, "fade", fog.fade);
        read(json, "sunGlow", fog.sunGlow);
    }

    static nlohmann::json toJson(const components::Wind& wind)
    {
        return {{"direction", toNumber(wind.direction)}, {"strength", toNumber(wind.strength)}, {"gusts", toNumber(wind.gusts)}};
    }

    static void fromJson(const nlohmann::json& json, components::Wind& wind)
    {
        read(json, "direction", wind.direction);
        read(json, "strength", wind.strength);
        read(json, "gusts", wind.gusts);
    }

    static nlohmann::json toJson(const components::Terrain& terrain)
    {
        return {{"size", toNumber(terrain.size)}, {"textureSize", toNumber(terrain.textureSize)}, {"steepAngle", toNumber(terrain.steepAngle)}};
    }

    static void fromJson(const nlohmann::json& json, components::Terrain& terrain)
    {
        read(json, "size", terrain.size);
        read(json, "textureSize", terrain.textureSize);
        read(json, "steepAngle", terrain.steepAngle);
    }

    static nlohmann::json toJson(const components::TerrainGenerator& generator)
    {
        return {{"height", toNumber(generator.height)}, {"hillSize", toNumber(generator.hillSize)}, {"seed", generator.seed}};
    }

    static void fromJson(const nlohmann::json& json, components::TerrainGenerator& generator)
    {
        read(json, "height", generator.height);
        read(json, "hillSize", generator.hillSize);
        read(json, "seed", generator.seed);
    }

    static nlohmann::json toJson(const components::TerrainShape& shape)
    {
        const char* mode = shape.mode == components::TerrainShape::Mode::Flat ? "flat" : "add";
        return {{"mode", mode}, {"size", toNumber(shape.size)}, {"height", toNumber(shape.height)}, {"softEdge", toNumber(shape.softEdge)}};
    }

    static void fromJson(const nlohmann::json& json, components::TerrainShape& shape)
    {
        read(json, "size", shape.size);
        read(json, "height", shape.height);
        read(json, "softEdge", shape.softEdge);
        shape.mode = json.value("mode", "add") == "flat" ? components::TerrainShape::Mode::Flat : components::TerrainShape::Mode::Add;
    }

    static nlohmann::json toJson(const Override<float>& number)
    {
        return {{"enabled", number.enabled}, {"value", toNumber(number.value)}};
    }

    static nlohmann::json toJson(const Override<math::Vec3>& color)
    {
        return {{"enabled", color.enabled}, {"value", toJson(color.value)}};
    }

    template<typename T>
    static void read(const nlohmann::json& json, const char* key, Override<T>& wanted)
    {
        if(const auto found = json.find(key); found != json.end())
        {
            read(*found, "enabled", wanted.enabled);
            read(*found, "value", wanted.value);
        }
    }

    static nlohmann::json toJson(const components::PostProcessVolume::Tones& tones)
    {
        return {{"color", toJson(tones.color)}, {"brightness", toJson(tones.brightness)}, {"saturation", toJson(tones.saturation)}};
    }

    static void read(const nlohmann::json& json, const char* key, components::PostProcessVolume::Tones& tones)
    {
        if(const auto found = json.find(key); found != json.end())
        {
            read(*found, "color", tones.color);
            read(*found, "brightness", tones.brightness);
            read(*found, "saturation", tones.saturation);
        }
    }

    static nlohmann::json toJson(const components::PostProcessVolume& volume)
    {
        return {{"size", toJson(volume.size)}, {"fadeDistance", toNumber(volume.fadeDistance)}, {"priority", toNumber(volume.priority)}, {"wholeScene", volume.wholeScene},
            {"temperature", toJson(volume.temperature)}, {"tint", toJson(volume.tint)}, {"contrast", toJson(volume.contrast)}, {"saturation", toJson(volume.saturation)},
            {"shadows", toJson(volume.shadows)}, {"midtones", toJson(volume.midtones)}, {"highlights", toJson(volume.highlights)}};
    }

    static void fromJson(const nlohmann::json& json, components::PostProcessVolume& volume)
    {
        read(json, "size", volume.size);
        read(json, "fadeDistance", volume.fadeDistance);
        read(json, "priority", volume.priority);
        read(json, "wholeScene", volume.wholeScene);
        read(json, "temperature", volume.temperature);
        read(json, "tint", volume.tint);
        read(json, "contrast", volume.contrast);
        read(json, "saturation", volume.saturation);
        read(json, "shadows", volume.shadows);
        read(json, "midtones", volume.midtones);
        read(json, "highlights", volume.highlights);
    }

    static nlohmann::json toJson(const components::LifeSpan& life)
    {
        return {{"seconds", toNumber(life.seconds)}, {"fadeIn", toNumber(life.fadeIn)}, {"fadeOut", toNumber(life.fadeOut)}};
    }

    static void fromJson(const nlohmann::json& json, components::LifeSpan& life)
    {
        read(json, "seconds", life.seconds);
        read(json, "fadeIn", life.fadeIn);
        read(json, "fadeOut", life.fadeOut);
    }

    static nlohmann::json toJson(const components::RigidBody& body)
    {
        return {{"mass", toNumber(body.mass)}, {"gravityScale", toNumber(body.gravityScale)}, {"linearDamping", toNumber(body.linearDamping)},
            {"angularDamping", toNumber(body.angularDamping)}, {"kinematic", body.kinematic}, {"continuousCollision", body.continuousCollision},
            {"lockRotation", body.lockRotation}};
    }

    static void fromJson(const nlohmann::json& json, components::RigidBody& body)
    {
        read(json, "mass", body.mass);
        read(json, "gravityScale", body.gravityScale);
        read(json, "linearDamping", body.linearDamping);
        read(json, "angularDamping", body.angularDamping);
        read(json, "kinematic", body.kinematic);
        read(json, "continuousCollision", body.continuousCollision);
        read(json, "lockRotation", body.lockRotation);
    }

    static nlohmann::json toJson(const components::BoxCollider& box)
    {
        return {{"center", toJson(box.center)}, {"size", toJson(box.size)}, {"friction", toNumber(box.friction)}, {"bounciness", toNumber(box.bounciness)},
            {"trigger", box.trigger}};
    }

    static void fromJson(const nlohmann::json& json, components::BoxCollider& box)
    {
        read(json, "center", box.center);
        read(json, "size", box.size);
        read(json, "friction", box.friction);
        read(json, "bounciness", box.bounciness);
        read(json, "trigger", box.trigger);
    }

    static nlohmann::json toJson(const components::SphereCollider& sphere)
    {
        return {{"center", toJson(sphere.center)}, {"radius", toNumber(sphere.radius)}, {"friction", toNumber(sphere.friction)}, {"bounciness", toNumber(sphere.bounciness)},
            {"trigger", sphere.trigger}};
    }

    static void fromJson(const nlohmann::json& json, components::SphereCollider& sphere)
    {
        read(json, "center", sphere.center);
        read(json, "radius", sphere.radius);
        read(json, "friction", sphere.friction);
        read(json, "bounciness", sphere.bounciness);
        read(json, "trigger", sphere.trigger);
    }

    static nlohmann::json toJson(const components::CapsuleCollider& capsule)
    {
        return {{"center", toJson(capsule.center)}, {"radius", toNumber(capsule.radius)}, {"height", toNumber(capsule.height)},
            {"friction", toNumber(capsule.friction)}, {"bounciness", toNumber(capsule.bounciness)}, {"trigger", capsule.trigger}};
    }

    static void fromJson(const nlohmann::json& json, components::CapsuleCollider& capsule)
    {
        read(json, "center", capsule.center);
        read(json, "radius", capsule.radius);
        read(json, "height", capsule.height);
        read(json, "friction", capsule.friction);
        read(json, "bounciness", capsule.bounciness);
        read(json, "trigger", capsule.trigger);
    }

    static nlohmann::json toJson(const components::Character& character)
    {
        return {{"center", toJson(character.center)}, {"radius", toNumber(character.radius)}, {"height", toNumber(character.height)},
            {"steepestSlope", toNumber(character.steepestSlope)}, {"stepHeight", toNumber(character.stepHeight)}, {"mass", toNumber(character.mass)},
            {"strength", toNumber(character.strength)}, {"gravityScale", toNumber(character.gravityScale)}};
    }

    static void fromJson(const nlohmann::json& json, components::Character& character)
    {
        read(json, "center", character.center);
        read(json, "radius", character.radius);
        read(json, "height", character.height);
        read(json, "steepestSlope", character.steepestSlope);
        read(json, "stepHeight", character.stepHeight);
        read(json, "mass", character.mass);
        read(json, "strength", character.strength);
        read(json, "gravityScale", character.gravityScale);
    }

    static nlohmann::json toJson(const components::Scripts& scripts)
    {
        nlohmann::json json = nlohmann::json::array();

        for(const std::string& name : scripts.names)
            json.push_back(nlohmann::json{{"name", name}});

        return json;
    }

    static void fromJson(const nlohmann::json& json, components::Scripts& scripts)
    {
        for(const nlohmann::json& script : json)
            scripts.names.push_back(script.at("name").get<std::string>());
    }

    static nlohmann::json toJson(const components::MissingMesh& missing)
    {
        return {{"asset", missing.asset.toString()}, {"mesh", missing.mesh}, {"lastPath", missing.lastPath}};
    }

    static void fromJson(const nlohmann::json& json, components::MissingMesh& missing)
    {
        const std::optional<assets::AssetId> id = assets::AssetId::fromString(json.at("asset").get<std::string>());

        if(!id)
            throw std::invalid_argument("invalid asset id");

        missing.asset = *id;
        json.at("mesh").get_to(missing.mesh);
        read(json, "lastPath", missing.lastPath);
    }

    static void fromJson(const nlohmann::json& json, components::OwnMaterials& materials)
    {
        for(const auto& [modelMaterial, file] : json.items())
        {
            if(std::optional<assets::AssetReference> reference = assets::readReference(file))
                materials.set(modelMaterial, std::move(*reference));
        }
    }

    static void fromJson(const nlohmann::json& json, components::Decal& decal)
    {
        read(json, "size", decal.size);
        read(json, "sortOrder", decal.sortOrder);
        read(json, "fadeAngle", decal.fadeAngle);
        read(json, "softEnds", decal.softEnds);
        read(json, "fadeScreenSize", decal.fadeScreenSize);

        if(const auto material = json.find("material"); material != json.end())
            decal.material = assets::readReference(*material).value_or(assets::AssetReference{});
    }

    template<typename T>
    static void saveComponent(nlohmann::json& json, const char* key, Entity entity)
    {
        if(const T* component = entity.get<T>())
            json[key] = toJson(*component);
    }

    template<typename T>
    static void loadComponent(const nlohmann::json& json, const char* key, Entity entity)
    {
        const auto found = json.find(key);

        if(found == json.end())
            return;

        T component;
        fromJson(*found, component);
        entity.add<T>(std::move(component));
    }

    static void loadStaticMesh(const nlohmann::json& json, Entity entity, const PrimitiveLoader& loadPrimitive)
    {
        const auto found = json.find("staticMesh");

        if(found == json.end())
            return;

        if(const auto primitive = found->find("primitive"); primitive != found->end())
        {
            const MeshId mesh = loadPrimitive(findPrimitive(primitive->get<std::string>()));
            entity.add<components::StaticMesh>(components::StaticMesh{mesh});
            return;
        }

        loadComponent<components::MissingMesh>(json, "staticMesh", entity);
    }

    static nlohmann::json describeMesh(components::MissingMesh reference, const assets::AssetDatabase& database)
    {
        if(const auto source = database.findPath(reference.asset))
            reference.lastPath = database.makeReference(*source).lastPath;

        return toJson(reference);
    }

    static nlohmann::json describeMaterial(const assets::AssetReference& file, const assets::AssetDatabase& database)
    {
        nlohmann::json json;
        const std::optional<std::filesystem::path> path = database.findPath(file);
        assets::writeReference(path ? database.makeReference(*path) : file, json);
        return json;
    }

    static nlohmann::json describeMaterials(const components::OwnMaterials& materials, const assets::AssetDatabase& database)
    {
        nlohmann::json json = nlohmann::json::object();

        for(const auto& [modelMaterial, file] : materials.getFiles())
            json[modelMaterial] = describeMaterial(file, database);

        return json;
    }

    static nlohmann::json describeDecal(const components::Decal& decal, const assets::AssetDatabase& database)
    {
        nlohmann::json json{{"size", toJson(decal.size)}, {"sortOrder", decal.sortOrder}, {"fadeAngle", toNumber(decal.fadeAngle)}, {"softEnds", toNumber(decal.softEnds)}, {"fadeScreenSize", toNumber(decal.fadeScreenSize)}};

        if(decal.hasMaterial())
            json["material"] = describeMaterial(decal.material, database);

        return json;
    }

    nlohmann::json writeObject(Entity entity, const AssetStore& assets, const assets::AssetDatabase& database)
    {
        nlohmann::json json;
        json["transform"] = toJson(entity.getTransform());

        if(const auto* name = entity.get<components::Name>())
            json["name"] = name->value;

        if(entity.get<components::AlwaysLoaded>())
            json["alwaysLoaded"] = true;

        if(entity.get<components::NoDecals>())
            json["receivesDecals"] = false;

        if(const auto* missing = entity.get<components::MissingMesh>())
            json["staticMesh"] = describeMesh(*missing, database);

        if(const auto* staticMesh = entity.get<components::StaticMesh>())
        {
            const Mesh* mesh = assets.get(staticMesh->mesh);

            if(mesh && mesh->primitive != Primitive::None)
                json["staticMesh"] = {{"primitive", getPrimitiveName(mesh->primitive)}};
            else if(mesh && mesh->source.isValid())
                json["staticMesh"] = describeMesh({mesh->source, mesh->name, {}}, database);
        }

        if(const auto* materials = entity.get<components::OwnMaterials>(); materials && !materials->isEmpty())
            json["materials"] = describeMaterials(*materials, database);

        if(const auto* decal = entity.get<components::Decal>())
            json["decal"] = describeDecal(*decal, database);

        saveComponent<components::LifeSpan>(json, "lifeSpan", entity);
        saveComponent<components::Camera>(json, "camera", entity);
        saveComponent<components::DirectionalLight>(json, "directionalLight", entity);
        saveComponent<components::PointLight>(json, "pointLight", entity);
        saveComponent<components::SpotLight>(json, "spotLight", entity);
        saveComponent<components::Sky>(json, "sky", entity);
        saveComponent<components::LightProbes>(json, "lightProbes", entity);
        saveComponent<components::Fog>(json, "fog", entity);
        saveComponent<components::Wind>(json, "wind", entity);
        saveComponent<components::Terrain>(json, "terrain", entity);
        saveComponent<components::TerrainGenerator>(json, "terrainGenerator", entity);
        saveComponent<components::TerrainShape>(json, "terrainShape", entity);
        saveComponent<components::PostProcessVolume>(json, "postProcessVolume", entity);
        saveComponent<components::RigidBody>(json, "rigidBody", entity);
        saveComponent<components::BoxCollider>(json, "boxCollider", entity);
        saveComponent<components::SphereCollider>(json, "sphereCollider", entity);
        saveComponent<components::CapsuleCollider>(json, "capsuleCollider", entity);
        saveComponent<components::Character>(json, "character", entity);
        saveComponent<components::Scripts>(json, "scripts", entity);
        return json;
    }

    void readObject(const nlohmann::json& json, Entity entity, const PrimitiveLoader& loadPrimitive)
    {
        fromJson(json.at("transform"), entity.transform());

        if(const auto name = json.find("name"); name != json.end())
            entity.add<components::Name>(components::Name{name->get<std::string>()});

        if(json.value("alwaysLoaded", false))
            entity.add<components::AlwaysLoaded>();

        if(!json.value("receivesDecals", true))
            entity.add<components::NoDecals>();

        loadStaticMesh(json, entity, loadPrimitive);
        loadComponent<components::OwnMaterials>(json, "materials", entity);
        loadComponent<components::Decal>(json, "decal", entity);
        loadComponent<components::LifeSpan>(json, "lifeSpan", entity);
        loadComponent<components::Camera>(json, "camera", entity);
        loadComponent<components::DirectionalLight>(json, "directionalLight", entity);
        loadComponent<components::PointLight>(json, "pointLight", entity);
        loadComponent<components::SpotLight>(json, "spotLight", entity);
        loadComponent<components::Sky>(json, "sky", entity);
        loadComponent<components::LightProbes>(json, "lightProbes", entity);
        loadComponent<components::Fog>(json, "fog", entity);
        loadComponent<components::Wind>(json, "wind", entity);
        loadComponent<components::Terrain>(json, "terrain", entity);
        loadComponent<components::TerrainGenerator>(json, "terrainGenerator", entity);
        loadComponent<components::TerrainShape>(json, "terrainShape", entity);
        loadComponent<components::PostProcessVolume>(json, "postProcessVolume", entity);
        loadComponent<components::RigidBody>(json, "rigidBody", entity);
        loadComponent<components::BoxCollider>(json, "boxCollider", entity);
        loadComponent<components::SphereCollider>(json, "sphereCollider", entity);
        loadComponent<components::CapsuleCollider>(json, "capsuleCollider", entity);
        loadComponent<components::Character>(json, "character", entity);
        loadComponent<components::Scripts>(json, "scripts", entity);
    }
} //namespace vlx::engine
