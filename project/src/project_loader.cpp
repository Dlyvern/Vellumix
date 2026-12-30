#include "vellumix/project/project.hpp"

#include "vellumix/core/log.hpp"
#include "vellumix/core/path.hpp"
#include "nlohmann/json.hpp"

#include <exception>
#include <fstream>
#include <string>
#include <system_error>
#include <utility>
#include <vector>

namespace
{
    constexpr int k_formatVersion = 1;
} //namespace

namespace vlx::project
{
    bool loadProject(const std::filesystem::path& path, Project& out)
    {
        if(path.extension() != k_projectExtension)
        {
            VLX_ERROR("Not a {} file: {}", k_projectExtension, core::toUtf8(path));
            return false;
        }

        std::ifstream stream(path);

        if(!stream)
        {
            VLX_ERROR("Failed to open project: {}", core::toUtf8(path));
            return false;
        }

        try
        {
            const nlohmann::json json = nlohmann::json::parse(stream);
            const int formatVersion = json.at("formatVersion").get<int>();

            if(formatVersion != k_formatVersion)
            {
                VLX_ERROR("Project format {} is not supported: {}", formatVersion, core::toUtf8(path));
                return false;
            }

            Project project;
            project.name = json.at("name").get<std::string>();
            project.engineVersion = json.at("engineVersion").get<std::string>();
            project.defaultScene = json.value("defaultScene", std::string());
            project.icon = json.value("icon", std::string());
            project.libraries = json.value("libraries", std::vector<std::string>());
            project.file = std::filesystem::absolute(path);

            out = std::move(project);
            return true;
        }
        catch(const std::exception& error)
        {
            VLX_ERROR("Failed to read project {}: {}", core::toUtf8(path), error.what());
            return false;
        }

    }

    bool saveProject(const Project& project)
    {
        std::filesystem::path temporary = project.file;
        temporary += ".tmp";

        try
        {
            nlohmann::ordered_json json = nlohmann::ordered_json::object();

            if(std::ifstream stream(project.file); stream)
                json = nlohmann::ordered_json::parse(stream);

            json["formatVersion"] = k_formatVersion;
            json["name"] = project.name;
            json["engineVersion"] = project.engineVersion;

            const auto writeOptional = [&json](const char* key, const std::string& value)
            {
                if(value.empty())
                    json.erase(key);
                else
                    json[key] = value;
            };

            writeOptional("defaultScene", project.defaultScene);
            writeOptional("icon", project.icon);

            if(!project.libraries.empty())
                json["libraries"] = project.libraries;

            const std::string text = json.dump(4);

            std::ofstream stream(temporary);
            stream << text << '\n';
            stream.close();

            if(!stream)
                throw std::filesystem::filesystem_error("write failed", temporary, std::make_error_code(std::errc::io_error));

            std::filesystem::rename(temporary, project.file);
            return true;
        }
        catch(const std::exception& error)
        {
            std::error_code removeError;
            std::filesystem::remove(temporary, removeError);

            VLX_ERROR("Failed to save project {}: {}", core::toUtf8(project.file), error.what());
            return false;
        }
    }
} //namespace vlx::project