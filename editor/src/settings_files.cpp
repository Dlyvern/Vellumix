#include "settings_files.hpp"

#include "settings_json.hpp"

#include "vellumix/core/log.hpp"
#include "vellumix/core/path.hpp"

#include <nlohmann/json.hpp>

#include <exception>
#include <fstream>
#include <system_error>
#include <utility>

namespace vlx::editor
{
    namespace
    {
        constexpr const char* k_personExplanation = R"(; Settings of the Vellumix editor on this computer. They are only for you and change no project.
;
; default = the value of the open project (its file Config\settings.ini),
;           or the value of Vellumix if the project has none.
; To choose yourself, write another value after the =. Lines with ; are only explanations.
; A mistake breaks nothing: the default is used, and the log of the editor names the line.
; Delete this file to reset everything. The editor reads it when it starts.
;
; Slow PC? Start with overall = low.
)";

        constexpr const char* k_projectExplanation = R"(; Settings of this project. Everybody who opens it starts with them.
;
; default = the value of Vellumix.
; To choose something else, write another value after the =. Lines with ; are only explanations.
; What a person chooses in the settings of the editor counts more, but nobody else sees that.
; A mistake breaks nothing: the default is used, and the log of the editor names the line.
; Delete this file to reset everything. The editor reads it when it starts.
)";
    } //namespace

    static void takeOver(const std::filesystem::path& oldFile, engine::SettingsFile& person)
    {
        try
        {
            std::ifstream stream(oldFile);
            EditorSettings old;
            readSettings(nlohmann::json::parse(stream), old);
            stream.close();

            for(const engine::SettingSection& section : engine::getSettingSections())
            {
                for(const engine::Setting& setting : section.settings)
                {
                    const bool measured = setting.getName() == "exposure" && old.autoExposure.enabled;

                    if(setting.isLevel() || measured || setting.read(old) == setting.read({}))
                        continue;

                    if(section.scope == engine::SettingScope::Project)
                        VLX_WARN("{} = {} was not taken over from {}, it belongs to a project now", setting.getName(), setting.format(setting.read(old)), core::toUtf8(oldFile.filename()));
                    else
                        person.set(setting.getName(), setting.read(old));
                }
            }

            person.save();
            person.create();

            std::filesystem::path kept = oldFile;
            kept += ".old";

            if(std::filesystem::exists(person.getPath()))
                std::filesystem::rename(oldFile, kept);
        }
        catch(const std::exception& exception)
        {
            VLX_ERROR("Failed to take over the settings from {}: {}", core::toUtf8(oldFile), exception.what());
        }
    }

    engine::SettingsLayers openSettings(const std::filesystem::path& personFile, const std::filesystem::path& projectFile)
    {
        engine::SettingsFile project(engine::SettingsLayer::Project, projectFile, k_projectExplanation);
        engine::SettingsFile person(engine::SettingsLayer::Person, personFile, k_personExplanation);
        std::error_code error;

        if(const std::filesystem::path oldFile = personFile.parent_path() / "settings.json"; !personFile.empty() && !std::filesystem::exists(personFile, error) && std::filesystem::exists(oldFile, error))
            takeOver(oldFile, person);

        person.create();
        person.load();
        project.load();
        return {std::move(project), std::move(person)};
    }
} //namespace vlx::editor
