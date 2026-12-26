#include "json_file.hpp"

#include "vellumix/core/log.hpp"
#include "vellumix/core/path.hpp"
#include "nlohmann/json.hpp"

#include <exception>
#include <fstream>
#include <stdexcept>
#include <string>
#include <system_error>

namespace vlx::folio
{
    bool saveJson(const std::filesystem::path& file, const nlohmann::ordered_json& json)
    {
        std::filesystem::path temporary = file;
        temporary += ".tmp";

        try
        {
            const std::string text = json.dump(4);

            std::filesystem::create_directories(file.parent_path());

            std::ofstream stream(temporary);
            stream << text << '\n';
            stream.close();

            if(!stream)
                throw std::runtime_error("write failed");

            std::filesystem::rename(temporary, file);
            return true;
        }
        catch(const std::exception& exception)
        {
            std::error_code error;
            std::filesystem::remove(temporary, error);

            VLX_ERROR("Failed to save {}: {}", core::toUtf8(file), exception.what());
            return false;
        }
    }
} //namespace vlx::folio
