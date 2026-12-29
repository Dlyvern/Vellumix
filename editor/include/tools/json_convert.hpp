#ifndef VLX_EDITOR_TOOLS_JSON_CONVERT_HPP
#define VLX_EDITOR_TOOLS_JSON_CONVERT_HPP

#include "tool_result.hpp"

#include "engine/probe_fill_status.hpp"
#include "vellumix/math/math.hpp"

#include <nlohmann/json_fwd.hpp>

#include <cstdint>
#include <filesystem>
#include <string>

namespace vlx::editor::tools
{
    double toNumber(float value);
    nlohmann::json toJson(const math::Vec3& value);
    nlohmann::json toJson(const engine::ProbeFillStatus& status);

    bool read(const nlohmann::json& object, const char* key, float& value);
    bool read(const nlohmann::json& object, const char* key, math::Vec3& value);
    bool read(const nlohmann::json& object, const char* key, uint32_t& value);
    std::filesystem::path readPath(const nlohmann::json& object, const char* key);

    std::string dump(const nlohmann::json& value);
    ToolResult toResult(const nlohmann::json& value);
} //namespace vlx::editor::tools

#endif //VLX_EDITOR_TOOLS_JSON_CONVERT_HPP
