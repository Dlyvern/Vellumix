#include "remembered_areas.hpp"

#include "vellumix/core/log.hpp"
#include "vellumix/core/path.hpp"

#include <nlohmann/json.hpp>

#include <array>
#include <exception>
#include <fstream>
#include <string>
#include <system_error>
#include <utility>

namespace vlx::editor
{
    static nlohmann::json readScenes(const std::filesystem::path& file)
    {
        std::ifstream stream(file);

        if(!stream)
            return nlohmann::json::object();

        nlohmann::json scenes = nlohmann::json::parse(stream, nullptr, false);
        return scenes.is_object() ? scenes : nlohmann::json::object();
    }

    RememberedAreas::RememberedAreas(std::filesystem::path file) : m_file(std::move(file))
    {

    }

    std::optional<RememberedArea> RememberedAreas::find(engine::assets::AssetId scene) const
    {
        if(m_file.empty())
            return std::nullopt;

        const nlohmann::json scenes = readScenes(m_file);
        const auto found = scenes.find(scene.toString());

        if(found == scenes.end())
            return std::nullopt;

        try
        {
            RememberedArea area;

            for(const nlohmann::json& name : found->at("cells"))
            {
                if(const std::optional<engine::CellPlace> place = engine::CellPlace::fromName(name.get<std::string>()))
                    area.cells.push_back(*place);
            }

            const auto position = found->at("position").get<std::array<float, 3>>();
            area.view = {{position[0], position[1], position[2]}, found->at("yaw").get<float>(), found->at("pitch").get<float>()};
            return area;
        }
        catch(const std::exception& error)
        {
            VLX_WARN("The areas of the last time can not be read from {}: {}", core::toUtf8(m_file), error.what());
            return std::nullopt;
        }
    }

    void RememberedAreas::remember(engine::assets::AssetId scene, const RememberedArea& area) const
    {
        if(m_file.empty())
            return;

        nlohmann::json cells = nlohmann::json::array();

        for(const engine::CellPlace& place : area.cells)
            cells.push_back(place.getName());

        const WorldView& view = area.view;
        nlohmann::json scenes = readScenes(m_file);
        scenes[scene.toString()] = {{"cells", std::move(cells)}, {"position", {view.position.x, view.position.y, view.position.z}}, {"yaw", view.yaw}, {"pitch", view.pitch}};

        std::error_code error;
        std::filesystem::create_directories(m_file.parent_path(), error);

        std::filesystem::path temporary = m_file;
        temporary += ".tmp";

        std::ofstream stream(temporary);
        stream << scenes.dump(1);
        stream.close();

        if(stream)
            std::filesystem::rename(temporary, m_file, error);

        if(!stream || error)
            VLX_WARN("The loaded areas could not be saved to {}", core::toUtf8(m_file));
    }
} //namespace vlx::editor
