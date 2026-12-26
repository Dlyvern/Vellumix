#include "settings_file.hpp"

#include "settings_json.hpp"

#include "vellumix/core/log.hpp"
#include "vellumix/core/path.hpp"

#include <nlohmann/json.hpp>

#include <array>
#include <exception>
#include <fstream>
#include <stdexcept>
#include <system_error>
#include <utility>

namespace vlx::editor
{
    namespace
    {
        constexpr int k_formatVersion = 1;
        constexpr std::array<const char*, 3> k_unsavedNames{"view", "light_clustering", "show_probes"};
    } //namespace

    SettingsFile::SettingsFile(std::filesystem::path path) : m_path(std::move(path))
    {

    }

    void SettingsFile::load(EditorSettings& settings) const
    {
        std::error_code error;

        if(m_path.empty() || !std::filesystem::exists(m_path, error))
            return;

        try
        {
            std::ifstream stream(m_path);
            nlohmann::json json = nlohmann::json::parse(stream);

            if(json.at("formatVersion").get<int>() != k_formatVersion)
                throw std::runtime_error("format version is not supported");

            for(const char* name : k_unsavedNames)
                json.erase(name);

            EditorSettings loaded = settings;
            readSettings(json, loaded);
            settings = loaded;
        }
        catch(const std::exception& exception)
        {
            VLX_ERROR("Failed to read {}, using the default settings: {}", core::toUtf8(m_path), exception.what());
        }
    }

    void SettingsFile::save(const EditorSettings& settings) const
    {
        if(m_path.empty())
            return;

        nlohmann::json json = describeSettings(settings);
        json["formatVersion"] = k_formatVersion;

        for(const char* name : k_unsavedNames)
            json.erase(name);

        std::error_code error;
        std::filesystem::create_directories(m_path.parent_path(), error);

        std::filesystem::path temporary = m_path;
        temporary += ".tmp";

        std::ofstream stream(temporary);
        stream << json.dump(4) << '\n';
        stream.close();

        if(stream)
            std::filesystem::rename(temporary, m_path, error);

        if(!stream || error)
            VLX_WARN("The settings could not be saved to {}", core::toUtf8(m_path));
    }
} //namespace vlx::editor
