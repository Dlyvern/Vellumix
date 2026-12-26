#include "tools/camera_tools.hpp"

#include "tools/camera_view.hpp"
#include "tools/json_convert.hpp"
#include "tools/tool_registry.hpp"

#include "editor_camera.hpp"

#include <nlohmann/json.hpp>

#include <string>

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
            .inputSchema = std::string(R"({"type": "object", "properties": {)") + k_cameraProperties + "}}",
            .run = [&](const nlohmann::json& arguments)
            {
                engine::Camera updated = camera.getCamera();
                applyCamera(arguments, updated);

                camera.cancelFocus();
                camera.getCamera() = updated;

                return toResult(describe(updated));
            }
        });
    }
} //namespace vlx::editor::tools
