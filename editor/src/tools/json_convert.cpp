#include "tools/json_convert.hpp"

#include "vellumix/core/path.hpp"

#include <nlohmann/json.hpp>

#include <array>
#include <charconv>
#include <cmath>
#include <limits>
#include <stdexcept>

namespace vlx::editor::tools
{
    namespace
    {
        float toFloat(const nlohmann::json& value, const char* key)
        {
            if(!value.is_number() || !std::isfinite(value.get<float>()))
                throw std::invalid_argument(std::string(key) + " must be a finite number");

            return value.get<float>();
        }
    } //namespace

    double toNumber(float value)
    {
        std::array<char, 64> text;
        const auto [end, error] = std::to_chars(text.data(), text.data() + text.size(), value);

        double number = value;
        std::from_chars(text.data(), end, number);
        return number;
    }

    nlohmann::json toJson(const math::Vec3& value)
    {
        return nlohmann::json::array({toNumber(value.x), toNumber(value.y), toNumber(value.z)});
    }

    nlohmann::json toJson(const engine::ProbeFillStatus& status)
    {
        constexpr std::array<const char*, 7> k_stateNames{"idle", "filling", "lighting", "finished", "stopped", "memory_full", "disk_full"};

        return
        {
            {"state", k_stateNames[static_cast<size_t>(status.state)]},
            {"places_found", status.foundPlaces},
            {"places_filled", status.filledPlaces},
            {"places_unchecked", status.uncheckedPlaces},
            {"places_lit", status.litPlaces}
        };
    }

    bool read(const nlohmann::json& object, const char* key, float& value)
    {
        const auto found = object.find(key);

        if(found == object.end())
            return false;

        value = toFloat(*found, key);
        return true;
    }

    bool read(const nlohmann::json& object, const char* key, math::Vec3& value)
    {
        const auto found = object.find(key);

        if(found == object.end())
            return false;

        if(!found->is_array() || found->size() != 3)
            throw std::invalid_argument(std::string(key) + " must be an array of 3 numbers");

        value = {toFloat((*found)[0], key), toFloat((*found)[1], key), toFloat((*found)[2], key)};
        return true;
    }

    bool read(const nlohmann::json& object, const char* key, uint32_t& value)
    {
        const auto found = object.find(key);

        if(found == object.end())
            return false;

        if(!found->is_number_unsigned() || found->get<uint64_t>() > std::numeric_limits<uint32_t>::max())
            throw std::invalid_argument(std::string(key) + " must be a whole number that is not negative");

        value = found->get<uint32_t>();
        return true;
    }

    std::filesystem::path readPath(const nlohmann::json& object, const char* key)
    {
        const std::filesystem::path path = core::fromUtf8(object.at(key).get<std::string>());

        if(!path.is_absolute())
            throw std::invalid_argument(std::string(key) + " must be an absolute path");

        return path;
    }

    std::string dump(const nlohmann::json& value)
    {
        return value.dump(-1, ' ', false, nlohmann::json::error_handler_t::replace);
    }

    ToolResult toResult(const nlohmann::json& value)
    {
        return ToolResult::text(dump(value));
    }
} //namespace vlx::editor::tools
