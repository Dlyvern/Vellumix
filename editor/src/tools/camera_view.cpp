#include "tools/camera_view.hpp"

#include "tools/json_convert.hpp"

#include "vellumix/core/text.hpp"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cctype>
#include <cmath>
#include <format>
#include <set>
#include <stdexcept>
#include <utility>

namespace vlx::editor::tools
{
    void applyCamera(const nlohmann::json& arguments, engine::Camera& camera)
    {
        math::Vec3 position = camera.getPosition();
        math::Vec3 target{0.0f};
        float yaw = camera.getYaw();
        float pitch = camera.getPitch();
        float fov = camera.getFOV();

        read(arguments, "position", position);
        const bool hasYaw = read(arguments, "yaw", yaw);
        const bool hasPitch = read(arguments, "pitch", pitch);
        read(arguments, "fov", fov);

        if(read(arguments, "look_at", target))
        {
            if(hasYaw || hasPitch)
                throw std::invalid_argument("Use either look_at or yaw and pitch, not both");

            const math::Vec3 offset = target - position;

            if(math::length(offset) < 0.0001f)
                throw std::invalid_argument("look_at is the camera position itself");

            yaw = math::degrees(std::atan2(offset.z, offset.x));
            pitch = math::degrees(std::atan2(offset.y, std::hypot(offset.x, offset.z)));
        }

        camera.setPosition(position);
        camera.setYaw(yaw);
        camera.setPitch(pitch);
        camera.setFOV(fov);
    }

    std::vector<CameraView> readViews(const nlohmann::json& views, const engine::Camera& current)
    {
        constexpr size_t k_maxViews = 200;
        constexpr size_t k_maxNameLength = 64;

        if(!views.is_array() || views.empty() || views.size() > k_maxViews)
            throw std::invalid_argument(std::format("views must be an array with 1 to {} views", k_maxViews));

        const auto checkKeys = [](const nlohmann::json& view, const std::set<std::string>& known)
        {
            if(!view.is_object())
                throw std::invalid_argument("A view must be an object");

            for(const auto& entry : view.items())
            {
                if(!known.contains(entry.key()))
                    throw std::invalid_argument(std::format("Unknown \"{}\" in a view", entry.key()));
            }
        };

        std::vector<CameraView> result;
        std::set<std::string> usedNames;

        for(const nlohmann::json& entry : views)
        {
            checkKeys(entry, {"name", "end", "position", "look_at", "yaw", "pitch", "fov"});

            CameraView view;
            view.name = entry.value("name", std::format("view_{:03}", result.size()));
            view.camera = current;
            applyCamera(entry, view.camera);

            const bool validName = !view.name.empty() && view.name.size() <= k_maxNameLength && std::all_of(view.name.begin(), view.name.end(), [](unsigned char character)
            {
                return character < 128 && (std::isalnum(character) || character == '_' || character == '-');
            });

            if(!validName)
                throw std::invalid_argument(std::format("\"{}\" is not a valid view name, use up to {} letters, digits, _ and -", view.name, k_maxNameLength));

            if(!usedNames.insert(core::toLower(view.name)).second)
                throw std::invalid_argument(std::format("Two views are called \"{}\"", view.name));

            if(entry.contains("end"))
            {
                checkKeys(entry["end"], {"position", "look_at", "yaw", "pitch", "fov"});
                view.end = view.camera;
                applyCamera(entry["end"], *view.end);
            }

            result.push_back(std::move(view));
        }

        return result;
    }

    engine::Camera blend(const engine::Camera& from, const engine::Camera& to, float amount)
    {
        engine::Camera camera = from;
        camera.setPosition(from.getPosition() + (to.getPosition() - from.getPosition()) * amount);
        camera.setYaw(from.getYaw() + std::remainder(to.getYaw() - from.getYaw(), 360.0f) * amount);
        camera.setPitch(from.getPitch() + (to.getPitch() - from.getPitch()) * amount);
        camera.setFOV(from.getFOV() + (to.getFOV() - from.getFOV()) * amount);
        return camera;
    }
} //namespace vlx::editor::tools
