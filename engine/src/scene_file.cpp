#include "engine/scene_file.hpp"

#include "assets/asset_json.hpp"
#include "json_number.hpp"

#include "engine/components/camera.hpp"
#include "engine/components/fog.hpp"
#include "engine/components/light.hpp"
#include "engine/components/light_probes.hpp"
#include "engine/components/missing_mesh.hpp"
#include "engine/components/name.hpp"
#include "engine/components/own_materials.hpp"
#include "engine/components/physics.hpp"
#include "engine/components/scripts.hpp"
#include "engine/components/sky.hpp"
#include "engine/components/static_mesh.hpp"
#include "engine/components/wind.hpp"

#include "vellumix/core/log.hpp"
#include "vellumix/core/path.hpp"

#include <nlohmann/json.hpp>

#include <array>
#include <chrono>
#include <exception>
#include <fstream>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <system_error>
#include <unordered_set>
#include <utility>
#include <vector>

namespace vlx::engine
{
    namespace
    {
        constexpr int k_formatVersion = 1;

        constexpr std::array<std::pair<Primitive, std::string_view>, 2> k_primitiveNames{{
            {Primitive::Cube, "cube"},
            {Primitive::Sphere, "sphere"}
        }};

        std::string_view getPrimitiveName(Primitive primitive)
        {
            for(const auto& [value, name] : k_primitiveNames)
            {
                if(value == primitive)
                    return name;
            }

            return {};
        }

        Primitive findPrimitive(std::string_view text)
        {
            for(const auto& [value, name] : k_primitiveNames)
            {
                if(name == text)
                    return value;
            }

            throw std::invalid_argument("unknown primitive " + std::string(text));
        }

        nlohmann::json toJson(const math::Vec3& value)
        {
            return nlohmann::json::array({toNumber(value.x), toNumber(value.y), toNumber(value.z)});
        }

        nlohmann::json toJson(const math::Quat& value)
        {
            return nlohmann::json::array({toNumber(value.x), toNumber(value.y), toNumber(value.z), toNumber(value.w)});
        }

        template<typename T>
        void read(const nlohmann::json& json, const char* key, T& value)
        {
            if(const auto found = json.find(key); found != json.end())
                found->get_to(value);
        }

        void read(const nlohmann::json& json, const char* key, math::Vec3& value)
        {
            if(const auto found = json.find(key); found != json.end())
            {
                const auto numbers = found->get<std::array<float, 3>>();
                value = {numbers[0], numbers[1], numbers[2]};
            }
        }

        void read(const nlohmann::json& json, const char* key, math::Quat& value)
        {
            if(const auto found = json.find(key); found != json.end())
            {
                const auto numbers = found->get<std::array<float, 4>>();
                value = math::Quat(numbers[3], numbers[0], numbers[1], numbers[2]);
            }
        }

        nlohmann::json toJson(const components::Transform& transform)
        {
            return {{"position", toJson(transform.position)}, {"rotation", toJson(transform.rotation)}, {"scale", toJson(transform.scale)}};
        }

        void fromJson(const nlohmann::json& json, components::Transform& transform)
        {
            read(json, "position", transform.position);
            read(json, "rotation", transform.rotation);
            read(json, "scale", transform.scale);
        }

        nlohmann::json toJson(const components::Camera& camera)
        {
            return {{"fieldOfView", toNumber(camera.fieldOfView)}, {"nearPlane", toNumber(camera.nearPlane)}, {"farPlane", toNumber(camera.farPlane)}};
        }

        void fromJson(const nlohmann::json& json, components::Camera& camera)
        {
            read(json, "fieldOfView", camera.fieldOfView);
            read(json, "nearPlane", camera.nearPlane);
            read(json, "farPlane", camera.farPlane);
        }

        nlohmann::json toJson(const components::DirectionalLight& light)
        {
            return {{"color", toJson(light.color)}, {"illuminance", toNumber(light.illuminance)}, {"castShadow", light.castShadow}};
        }

        void fromJson(const nlohmann::json& json, components::DirectionalLight& light)
        {
            read(json, "color", light.color);
            read(json, "illuminance", light.illuminance);
            read(json, "castShadow", light.castShadow);
        }

        nlohmann::json toJson(const components::PointLight& light)
        {
            return {{"color", toJson(light.color)}, {"intensity", toNumber(light.intensity)}, {"range", toNumber(light.range)}, {"castShadow", light.castShadow}};
        }

        void fromJson(const nlohmann::json& json, components::PointLight& light)
        {
            read(json, "color", light.color);
            read(json, "intensity", light.intensity);
            read(json, "range", light.range);
            read(json, "castShadow", light.castShadow);
        }

        nlohmann::json toJson(const components::SpotLight& light)
        {
            return {{"color", toJson(light.color)}, {"intensity", toNumber(light.intensity)}, {"range", toNumber(light.range)},
                {"innerConeAngle", toNumber(light.innerConeAngle)}, {"outerConeAngle", toNumber(light.outerConeAngle)}, {"castShadow", light.castShadow}};
        }

        void fromJson(const nlohmann::json& json, components::SpotLight& light)
        {
            read(json, "color", light.color);
            read(json, "intensity", light.intensity);
            read(json, "range", light.range);
            read(json, "innerConeAngle", light.innerConeAngle);
            read(json, "outerConeAngle", light.outerConeAngle);
            read(json, "castShadow", light.castShadow);
        }

        nlohmann::json toJson(const components::Sky& sky)
        {
            return {{"haze", toNumber(sky.haze)}, {"groundColor", toJson(sky.groundColor)}, {"sunDiskSize", toNumber(sky.sunDiskSize)},
                {"cloudCoverage", toNumber(sky.cloudCoverage)}, {"cloudDensity", toNumber(sky.cloudDensity)}, {"cloudAltitude", toNumber(sky.cloudAltitude)},
                {"highClouds", toNumber(sky.highClouds)}, {"windDirection", toNumber(sky.windDirection)}, {"windSpeed", toNumber(sky.windSpeed)}};
        }

        void fromJson(const nlohmann::json& json, components::Sky& sky)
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

        nlohmann::json toJson(const components::LightProbes& probes)
        {
            return {{"spacing", toNumber(probes.spacing)}, {"detail", probes.detail}, {"bounceStrength", toNumber(probes.bounceStrength)},
                {"glowStrength", toNumber(probes.glowStrength)}, {"leakProtection", toNumber(probes.leakProtection)}, {"reactionSpeed", toNumber(probes.reactionSpeed)}};
        }

        void fromJson(const nlohmann::json& json, components::LightProbes& probes)
        {
            read(json, "spacing", probes.spacing);
            read(json, "detail", probes.detail);
            read(json, "bounceStrength", probes.bounceStrength);
            read(json, "glowStrength", probes.glowStrength);
            read(json, "leakProtection", probes.leakProtection);
            read(json, "reactionSpeed", probes.reactionSpeed);
        }

        nlohmann::json toJson(const components::Fog& fog)
        {
            return {{"color", toJson(fog.color)}, {"density", toNumber(fog.density)}, {"height", toNumber(fog.height)},
                {"fade", toNumber(fog.fade)}, {"sunGlow", toNumber(fog.sunGlow)}};
        }

        void fromJson(const nlohmann::json& json, components::Fog& fog)
        {
            read(json, "color", fog.color);
            read(json, "density", fog.density);
            read(json, "height", fog.height);
            read(json, "fade", fog.fade);
            read(json, "sunGlow", fog.sunGlow);
        }

        nlohmann::json toJson(const components::Wind& wind)
        {
            return {{"direction", toNumber(wind.direction)}, {"strength", toNumber(wind.strength)}, {"gusts", toNumber(wind.gusts)}};
        }

        void fromJson(const nlohmann::json& json, components::Wind& wind)
        {
            read(json, "direction", wind.direction);
            read(json, "strength", wind.strength);
            read(json, "gusts", wind.gusts);
        }

        nlohmann::json toJson(const components::RigidBody& body)
        {
            return {{"mass", toNumber(body.mass)}, {"gravityScale", toNumber(body.gravityScale)}, {"linearDamping", toNumber(body.linearDamping)},
                {"angularDamping", toNumber(body.angularDamping)}, {"kinematic", body.kinematic}, {"continuousCollision", body.continuousCollision}};
        }

        void fromJson(const nlohmann::json& json, components::RigidBody& body)
        {
            read(json, "mass", body.mass);
            read(json, "gravityScale", body.gravityScale);
            read(json, "linearDamping", body.linearDamping);
            read(json, "angularDamping", body.angularDamping);
            read(json, "kinematic", body.kinematic);
            read(json, "continuousCollision", body.continuousCollision);
        }

        nlohmann::json toJson(const components::BoxCollider& box)
        {
            return {{"center", toJson(box.center)}, {"size", toJson(box.size)}, {"friction", toNumber(box.friction)}, {"bounciness", toNumber(box.bounciness)}};
        }

        void fromJson(const nlohmann::json& json, components::BoxCollider& box)
        {
            read(json, "center", box.center);
            read(json, "size", box.size);
            read(json, "friction", box.friction);
            read(json, "bounciness", box.bounciness);
        }

        nlohmann::json toJson(const components::SphereCollider& sphere)
        {
            return {{"center", toJson(sphere.center)}, {"radius", toNumber(sphere.radius)}, {"friction", toNumber(sphere.friction)}, {"bounciness", toNumber(sphere.bounciness)}};
        }

        void fromJson(const nlohmann::json& json, components::SphereCollider& sphere)
        {
            read(json, "center", sphere.center);
            read(json, "radius", sphere.radius);
            read(json, "friction", sphere.friction);
            read(json, "bounciness", sphere.bounciness);
        }

        nlohmann::json toJson(const components::CapsuleCollider& capsule)
        {
            return {{"center", toJson(capsule.center)}, {"radius", toNumber(capsule.radius)}, {"height", toNumber(capsule.height)},
                {"friction", toNumber(capsule.friction)}, {"bounciness", toNumber(capsule.bounciness)}};
        }

        void fromJson(const nlohmann::json& json, components::CapsuleCollider& capsule)
        {
            read(json, "center", capsule.center);
            read(json, "radius", capsule.radius);
            read(json, "height", capsule.height);
            read(json, "friction", capsule.friction);
            read(json, "bounciness", capsule.bounciness);
        }

        nlohmann::json toJson(const components::Scripts& scripts)
        {
            nlohmann::json json = nlohmann::json::array();

            for(const std::string& name : scripts.names)
                json.push_back(nlohmann::json{{"name", name}});

            return json;
        }

        void fromJson(const nlohmann::json& json, components::Scripts& scripts)
        {
            for(const nlohmann::json& script : json)
                scripts.names.push_back(script.at("name").get<std::string>());
        }

        nlohmann::json toJson(const components::MissingMesh& missing)
        {
            return {{"asset", missing.asset.toString()}, {"mesh", missing.mesh}, {"lastPath", missing.lastPath}};
        }

        void fromJson(const nlohmann::json& json, components::MissingMesh& missing)
        {
            const std::optional<assets::AssetId> id = assets::AssetId::fromString(json.at("asset").get<std::string>());

            if(!id)
                throw std::invalid_argument("invalid asset id");

            missing.asset = *id;
            json.at("mesh").get_to(missing.mesh);
            read(json, "lastPath", missing.lastPath);
        }

        void fromJson(const nlohmann::json& json, components::OwnMaterials& materials)
        {
            for(const auto& [modelMaterial, file] : json.items())
            {
                if(std::optional<assets::AssetReference> reference = assets::readReference(file))
                    materials.set(modelMaterial, std::move(*reference));
            }
        }

        template<typename T>
        void saveComponent(nlohmann::json& json, const char* key, Entity entity)
        {
            if(const T* component = entity.get<T>())
                json[key] = toJson(*component);
        }

        template<typename T>
        void loadComponent(const nlohmann::json& json, const char* key, Entity entity)
        {
            const auto found = json.find(key);

            if(found == json.end())
                return;

            T component;
            fromJson(*found, component);
            entity.add<T>(std::move(component));
        }

        void loadStaticMesh(const nlohmann::json& json, Entity entity, ModelLoader& models)
        {
            const auto found = json.find("staticMesh");

            if(found == json.end())
                return;

            if(const auto primitive = found->find("primitive"); primitive != found->end())
            {
                const MeshId mesh = models.loadPrimitive(findPrimitive(primitive->get<std::string>()));
                entity.add<components::StaticMesh>(components::StaticMesh{mesh});
                return;
            }

            loadComponent<components::MissingMesh>(json, "staticMesh", entity);
        }

        void loadEntities(const nlohmann::json& json, Scene& scene, ModelLoader& models)
        {
            std::vector<Entity> entities;

            for(const nlohmann::json& entityJson : json.at("entities"))
            {
                Entity entity = scene.createEntity();

                if(const auto parent = entityJson.find("parent"); parent != entityJson.end())
                    entity.setParent(entities.at(parent->get<size_t>()));

                entities.push_back(entity);
                fromJson(entityJson.at("transform"), entity.transform());

                if(const auto name = entityJson.find("name"); name != entityJson.end())
                    entity.add<components::Name>(components::Name{name->get<std::string>()});

                loadStaticMesh(entityJson, entity, models);
                loadComponent<components::OwnMaterials>(entityJson, "materials", entity);
                loadComponent<components::Camera>(entityJson, "camera", entity);
                loadComponent<components::DirectionalLight>(entityJson, "directionalLight", entity);
                loadComponent<components::PointLight>(entityJson, "pointLight", entity);
                loadComponent<components::SpotLight>(entityJson, "spotLight", entity);
                loadComponent<components::Sky>(entityJson, "sky", entity);
                loadComponent<components::LightProbes>(entityJson, "lightProbes", entity);
                loadComponent<components::Fog>(entityJson, "fog", entity);
                loadComponent<components::Wind>(entityJson, "wind", entity);
                loadComponent<components::RigidBody>(entityJson, "rigidBody", entity);
                loadComponent<components::BoxCollider>(entityJson, "boxCollider", entity);
                loadComponent<components::SphereCollider>(entityJson, "sphereCollider", entity);
                loadComponent<components::CapsuleCollider>(entityJson, "capsuleCollider", entity);
                loadComponent<components::Scripts>(entityJson, "scripts", entity);
            }

            if(const auto activeCamera = json.find("activeCamera"); activeCamera != json.end())
                scene.setActiveCamera(entities.at(activeCamera->get<size_t>()));
        }

        void loadMissingMeshes(Scene& scene, ModelLoader& models)
        {
            std::vector<assets::AssetId> ids;
            std::unordered_set<assets::AssetId> known;

            scene.each<components::MissingMesh>([&](Entity, const components::MissingMesh& missing)
            {
                if(known.insert(missing.asset).second)
                    ids.push_back(missing.asset);
            });

            models.loadInBackground(ids);
        }

        nlohmann::json describeMesh(components::MissingMesh reference, const assets::AssetDatabase& database)
        {
            if(const auto source = database.findPath(reference.asset))
                reference.lastPath = database.makeReference(*source).lastPath;

            return toJson(reference);
        }

        nlohmann::json describeMaterials(const components::OwnMaterials& materials, const assets::AssetDatabase& database)
        {
            nlohmann::json json = nlohmann::json::object();

            for(const auto& [modelMaterial, file] : materials.getFiles())
            {
                const std::optional<std::filesystem::path> path = database.findPath(file);
                assets::writeReference(path ? database.makeReference(*path) : file, json[modelMaterial]);
            }

            return json;
        }

        std::string toText(Scene& scene, const AssetStore& assets, const assets::AssetDatabase& database, uint32_t& skippedMeshes)
        {
            nlohmann::json entities = nlohmann::json::array();
            const Entity activeCamera = scene.getActiveCamera();
            std::optional<size_t> activeCameraIndex;

            const auto write = [&](const auto& writeChild, Entity entity, std::optional<size_t> parent) -> void
            {
                nlohmann::json json;

                if(parent)
                    json["parent"] = *parent;

                json["transform"] = toJson(entity.transform());

                if(const auto* name = entity.get<components::Name>())
                    json["name"] = name->value;

                if(const auto* missing = entity.get<components::MissingMesh>())
                    json["staticMesh"] = describeMesh(*missing, database);

                if(const auto* staticMesh = entity.get<components::StaticMesh>())
                {
                    const Mesh* mesh = assets.get(staticMesh->mesh);

                    if(mesh && mesh->primitive != Primitive::None)
                    {
                        json["staticMesh"] = {{"primitive", getPrimitiveName(mesh->primitive)}};
                    }
                    else if(mesh && mesh->source.isValid())
                    {
                        json["staticMesh"] = describeMesh({mesh->source, mesh->name, {}}, database);
                    }
                    else
                    {
                        ++skippedMeshes;
                    }
                }

                if(const auto* materials = entity.get<components::OwnMaterials>(); materials && !materials->isEmpty())
                    json["materials"] = describeMaterials(*materials, database);

                saveComponent<components::Camera>(json, "camera", entity);
                saveComponent<components::DirectionalLight>(json, "directionalLight", entity);
                saveComponent<components::PointLight>(json, "pointLight", entity);
                saveComponent<components::SpotLight>(json, "spotLight", entity);
                saveComponent<components::Sky>(json, "sky", entity);
                saveComponent<components::LightProbes>(json, "lightProbes", entity);
                saveComponent<components::Fog>(json, "fog", entity);
                saveComponent<components::Wind>(json, "wind", entity);
                saveComponent<components::RigidBody>(json, "rigidBody", entity);
                saveComponent<components::BoxCollider>(json, "boxCollider", entity);
                saveComponent<components::SphereCollider>(json, "sphereCollider", entity);
                saveComponent<components::CapsuleCollider>(json, "capsuleCollider", entity);
                saveComponent<components::Scripts>(json, "scripts", entity);

                const size_t index = entities.size();
                entities.push_back(std::move(json));

                if(entity == activeCamera)
                    activeCameraIndex = index;

                entity.eachChild([&](Entity child) { writeChild(writeChild, child, index); });
            };

            scene.eachRoot([&](Entity entity) { write(write, entity, std::nullopt); });

            nlohmann::json json = {{"formatVersion", k_formatVersion}, {"entities", std::move(entities)}};

            if(activeCameraIndex)
                json["activeCamera"] = *activeCameraIndex;

            return json.dump(4);
        }
    } //namespace

    std::optional<std::string> writeScene(Scene& scene, const AssetStore& assets, const assets::AssetDatabase& database)
    {
        try
        {
            uint32_t skippedMeshes = 0;
            return toText(scene, assets, database, skippedMeshes);
        }
        catch(const std::exception& error)
        {
            VLX_ERROR("Failed to write scene: {}", error.what());
            return std::nullopt;
        }
    }

    bool saveScene(const std::filesystem::path& path, Scene& scene, const AssetStore& assets, const assets::AssetDatabase& database)
    {
        std::filesystem::path temporary = path;
        temporary += ".tmp";

        try
        {
            uint32_t skippedMeshes = 0;
            const std::string text = toText(scene, assets, database, skippedMeshes);

            std::ofstream stream(temporary);
            stream << text << '\n';
            stream.close();

            if(!stream)
                throw std::filesystem::filesystem_error("write failed", temporary, std::make_error_code(std::errc::io_error));

            std::filesystem::rename(temporary, path);

            if(skippedMeshes > 0)
                VLX_WARN("{} entities were saved without their mesh, it is neither a primitive nor a project asset", skippedMeshes);

            VLX_INFO("Saved {} entities to {}", scene.getEntityCount(), core::toUtf8(path));
            return true;
        }
        catch(const std::exception& error)
        {
            std::error_code removeError;
            std::filesystem::remove(temporary, removeError);

            VLX_ERROR("Failed to save scene {}: {}", core::toUtf8(path), error.what());
            return false;
        }
    }

    bool loadScene(const std::filesystem::path& path, Scene& scene, ModelLoader& models)
    {
        const auto start = std::chrono::steady_clock::now();
        std::ifstream stream(path);

        if(!stream)
        {
            VLX_ERROR("Failed to open scene: {}", core::toUtf8(path));
            return false;
        }

        try
        {
            const nlohmann::json json = nlohmann::json::parse(stream);
            const int formatVersion = json.at("formatVersion").get<int>();

            if(formatVersion != k_formatVersion)
            {
                VLX_ERROR("Scene format {} is not supported: {}", formatVersion, core::toUtf8(path));
                return false;
            }

            Scene check("Check");
            loadEntities(json, check, models);

            models.cancelLoading();
            scene.clear();
            loadEntities(json, scene, models);
            loadMissingMeshes(scene, models);

            VLX_INFO("Loaded {} entities from {} in {:.1f} ms", scene.getEntityCount(), core::toUtf8(path), std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count());
            return true;
        }
        catch(const std::exception& error)
        {
            VLX_ERROR("Failed to read scene {}: {}", core::toUtf8(path), error.what());
            return false;
        }
    }
} //namespace vlx::engine
