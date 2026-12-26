#ifndef VLX_EDITOR_TOOLS_CAMERA_VIEW_HPP
#define VLX_EDITOR_TOOLS_CAMERA_VIEW_HPP

#include "engine/camera.hpp"

#include <nlohmann/json_fwd.hpp>

#include <optional>
#include <string>
#include <vector>

namespace vlx::editor::tools
{
    inline constexpr char k_cameraProperties[] = R"(
        "position": {"type": "array", "items": {"type": "number"}, "minItems": 3, "maxItems": 3, "description": "World position in metres"},
        "look_at": {"type": "array", "items": {"type": "number"}, "minItems": 3, "maxItems": 3, "description": "World position to look at"},
        "yaw": {"type": "number", "description": "Degrees. -90 looks along -Z, 0 along +X"},
        "pitch": {"type": "number", "description": "Degrees, -89 to 89, positive looks up"},
        "fov": {"type": "number", "description": "Vertical field of view in degrees, 1 to 179"}
    )";

    struct CameraView
    {
        std::string name;
        engine::Camera camera;
        std::optional<engine::Camera> end;
    };

    void applyCamera(const nlohmann::json& arguments, engine::Camera& camera);
    std::vector<CameraView> readViews(const nlohmann::json& views, const engine::Camera& current);
    engine::Camera blend(const engine::Camera& from, const engine::Camera& to, float amount);
} //namespace vlx::editor::tools

#endif //VLX_EDITOR_TOOLS_CAMERA_VIEW_HPP
