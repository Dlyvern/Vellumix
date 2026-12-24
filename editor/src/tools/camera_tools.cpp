#include "tools/camera_tools.hpp"

#include "tools/json_convert.hpp"
#include "tools/tool_registry.hpp"

#include "editor_camera.hpp"

#include <nlohmann/json.hpp>

#include <cmath>

namespace vlx::editor::tools
{
    namespace
    {
        nlohmann::json describe(const engine::Camera& camera)
        {
            return
            {
                {"position", toJson(camera.getPosition())},
                {"forward", toJson(camera.getForward())},
                {"yaw", toNumber(camera.getYaw())},
                {"pitch", toNumber(camera.getPitch())},
                {"fov", toNumber(camera.getFOV())}
            };
        }
    } //namespace

    void addCameraTools(ToolRegistry& tools, EditorCamera& camera)
    {
        tools.add({
            .name = "camera_get",
            .description = "Editor camera position (metres, Y up), forward direction, yaw, pitch and vertical field of view (degrees).",
            .inputSchema = R"({"type":"object","properties":{}})",
            .run = [&](const nlohmann::json&)
            {
                return toResult(describe(camera.getCamera()));
            }
        });

        tools.add({
            .name = "camera_set",
            .description = "Move or turn the editor camera. Every argument is optional. Use look_at instead of yaw and pitch to point it at a world position. Returns the new camera.",
            .inputSchema = R"({
                "type": "object",
                "properties": {
                    "position": {"type": "array", "items": {"type": "number"}, "minItems": 3, "maxItems": 3, "description": "World position in metres"},
                    "look_at": {"type": "array", "items": {"type": "number"}, "minItems": 3, "maxItems": 3, "description": "World position to look at"},
                    "yaw": {"type": "number", "description": "Degrees. -90 looks along -Z, 0 along +X"},
                    "pitch": {"type": "number", "description": "Degrees, -89 to 89, positive looks up"},
                    "fov": {"type": "number", "description": "Vertical field of view in degrees, 1 to 179"}
                }
            })",
            .run = [&](const nlohmann::json& arguments)
            {
                engine::Camera updated = camera.getCamera();

                math::Vec3 position = updated.getPosition();
                math::Vec3 target{0.0f};
                float yaw = updated.getYaw();
                float pitch = updated.getPitch();
                float fov = updated.getFOV();

                read(arguments, "position", position);
                const bool hasYaw = read(arguments, "yaw", yaw);
                const bool hasPitch = read(arguments, "pitch", pitch);
                read(arguments, "fov", fov);

                if(read(arguments, "look_at", target))
                {
                    if(hasYaw || hasPitch)
                        return ToolResult::error("Use either look_at or yaw and pitch, not both");

                    const math::Vec3 offset = target - position;

                    if(math::length(offset) < 0.0001f)
                        return ToolResult::error("look_at is the camera position itself");

                    yaw = math::degrees(std::atan2(offset.z, offset.x));
                    pitch = math::degrees(std::atan2(offset.y, std::hypot(offset.x, offset.z)));
                }

                updated.setPosition(position);
                updated.setYaw(yaw);
                updated.setPitch(pitch);
                updated.setFOV(fov);

                camera.cancelFocus();
                camera.getCamera() = updated;

                return toResult(describe(updated));
            }
        });
    }
} //namespace vlx::editor::tools
