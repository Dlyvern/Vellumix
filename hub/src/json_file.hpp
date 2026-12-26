#ifndef VLX_FOLIO_JSON_FILE_HPP
#define VLX_FOLIO_JSON_FILE_HPP

#include "nlohmann/json_fwd.hpp"

#include <filesystem>

namespace vlx::folio
{
    bool saveJson(const std::filesystem::path& file, const nlohmann::ordered_json& json);
} //namespace vlx::folio

#endif //VLX_FOLIO_JSON_FILE_HPP
