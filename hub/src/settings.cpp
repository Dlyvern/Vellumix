#include "settings.hpp"

#include "json_file.hpp"

#include "vellumix/core/log.hpp"
#include "vellumix/core/path.hpp"
#include "nlohmann/json.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <exception>
#include <fstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>

namespace vlx::folio
{
    namespace
    {
        constexpr int k_formatVersion = 1;
        constexpr std::array<std::string_view, 3> k_afterOpenNames{"keepOpen", "minimize", "close"};

        AfterOpen findAfterOpen(std::string_view name)
        {
            const auto found = std::ranges::find(k_afterOpenNames, name);

            if(found == k_afterOpenNames.end())
                throw std::runtime_error("unknown value for afterOpen");

            return static_cast<AfterOpen>(found - k_afterOpenNames.begin());
        }
    } //namespace

    SettingsFile::SettingsFile(std::filesystem::path file) : m_file(std::move(file))
    {

    }

    void SettingsFile::load()
    {
        std::error_code error;

        if(m_file.empty() || !std::filesystem::exists(m_file, error))
            return;

        try
        {
            std::ifstream stream(m_file);
            const nlohmann::json json = nlohmann::json::parse(stream);

            if(json.at("formatVersion").get<int>() != k_formatVersion)
                throw std::runtime_error("format version is not supported");

            Settings settings;
            settings.projectFolder = core::fromUtf8(json.at("projectFolder").get<std::string>());
            settings.afterOpen = findAfterOpen(json.at("afterOpen").get<std::string>());
            m_settings = std::move(settings);
        }
        catch(const std::exception& exception)
        {
            VLX_ERROR("Failed to read {}, using the default settings: {}", core::toUtf8(m_file), exception.what());
        }
    }

    bool SettingsFile::change(const Settings& settings)
    {
        m_settings = settings;

        if(m_file.empty())
            return false;

        nlohmann::ordered_json json;
        json["formatVersion"] = k_formatVersion;
        json["projectFolder"] = core::toUtf8(m_settings.projectFolder.generic_u8string());
        json["afterOpen"] = k_afterOpenNames[static_cast<size_t>(m_settings.afterOpen)];

        return saveJson(m_file, json);
    }

    const Settings& SettingsFile::getSettings() const
    {
        return m_settings;
    }
} //namespace vlx::folio
