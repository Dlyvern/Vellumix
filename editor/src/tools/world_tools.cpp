#include "tools/world_tools.hpp"

#include "tools/json_convert.hpp"
#include "tools/tool_registry.hpp"

#include "editor.hpp"
#include "scene_document.hpp"

#include "engine/cell_info.hpp"
#include "engine/cell_place.hpp"
#include "engine/far_world.hpp"
#include "engine/played_world.hpp"
#include "engine/scene.hpp"
#include "engine/world_cells.hpp"
#include "engine/world_settings.hpp"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <map>
#include <optional>
#include <stdexcept>
#include <string>
#include <vector>

namespace vlx::editor::tools
{
    using engine::CellPlace;
    using engine::CellState;
    using engine::CellStatus;

    static const char* getName(CellState state)
    {
        switch(state)
        {
            case CellState::Unloaded: return "unloaded";
            case CellState::Loading: return "loading";
            case CellState::Loaded: return "loaded";
            case CellState::Unloading: return "unloading";
        }

        return "";
    }

    static std::vector<CellPlace> choosePlaces(const Editor& editor, const nlohmann::json& arguments)
    {
        math::Vec3 center(0.0f);
        float radius = 0.0f;
        const bool hasCenter = read(arguments, "center", center);
        const bool hasRadius = read(arguments, "radius", radius);

        if(arguments.value("all", false))
            return editor.getDocument().findCells();

        if(!hasCenter || !hasRadius || radius < 0.0f)
            throw std::invalid_argument("Give center and radius, or all = true");

        return editor.getDocument().findCells(center, radius);
    }

    static nlohmann::json toNames(const std::vector<CellPlace>& places)
    {
        nlohmann::json names = nlohmann::json::array();

        for(const CellPlace& place : places)
            names.push_back(place.getName());

        return names;
    }

    static nlohmann::json describeFarVersions(const SceneDocument& document)
    {
        constexpr double k_megabyte = 1024.0 * 1024.0;

        const engine::FarWorld& farWorld = document.getFarWorld();
        const engine::FarStats stats = farWorld.getStats();

        return
        {
            {"visible", farWorld.isEnabled()},
            {"shown", stats.shownCount},
            {"in_memory", stats.loadedCount},
            {"loading", stats.loadingCount},
            {"being_made", document.isMakingFarVersions()},
            {"megabytes", toNumber(static_cast<float>(static_cast<double>(stats.bytes) / k_megabyte))}
        };
    }

    static ToolResult describeWorld(const Editor& editor, const nlohmann::json& arguments)
    {
        constexpr uint32_t k_usualLimit = 100;

        std::vector<CellStatus> cells = editor.getDocument().getCells().getCells();

        if(const engine::PlayedWorld* world = editor.getPlayedWorld())
        {
            const std::map<CellPlace, CellState> played = world->getCells();

            for(CellStatus& cell : cells)
            {
                if(const auto state = played.find(cell.place); state != played.end())
                    cell.state = state->second;
            }
        }

        const engine::Scene* scene = editor.getDocument().getScene();
        const engine::WorldSettings world = scene ? scene->getWorldSettings() : engine::WorldSettings{};
        const std::vector<CellPlace> places = arguments.contains("center") ? choosePlaces(editor, arguments) : editor.getDocument().findCells();
        uint32_t limit = k_usualLimit;
        read(arguments, "limit", limit);

        nlohmann::json list = nlohmann::json::array();
        size_t objects = 0;
        size_t loaded = 0;

        for(const CellStatus& cell : cells)
        {
            objects += cell.info->objectCount;
            loaded += cell.state == CellState::Loaded;

            if(list.size() >= limit || !std::ranges::binary_search(places, cell.place))
                continue;

            const math::Vec2 corner = cell.place.getCorner();

            list.push_back(
            {
                {"name", cell.place.getName()},
                {"state", getName(cell.state)},
                {"center", {toNumber(corner.x + CellPlace::k_size * 0.5f), toNumber(corner.y + CellPlace::k_size * 0.5f)}},
                {"objects", cell.info->objectCount},
                {"models", cell.info->models.size()},
                {"min", toJson(cell.info->bounds.min)},
                {"max", toJson(cell.info->bounds.max)}
            });
        }

        return toResult(
        {
            {"load_distance", toNumber(world.loadDistance)},
            {"load_everything", world.loadEverything},
            {"playing", editor.isPlaying()},
            {"cell_size", toNumber(CellPlace::k_size)},
            {"cells", cells.size()},
            {"loaded", loaded},
            {"objects_in_cells", objects},
            {"far_versions", describeFarVersions(editor.getDocument())},
            {"matches", places.size()},
            {"list", std::move(list)}
        });
    }

    static ToolResult setWorld(Editor& editor, const nlohmann::json& arguments)
    {
        if(editor.isPlaying())
            return ToolResult::error("The editor is playing the scene, the load distance can only be changed after it stops");

        engine::Scene* scene = editor.getDocument().getScene();

        if(!scene)
            return ToolResult::error("No scene is open");

        engine::WorldSettings world = scene->getWorldSettings();
        read(arguments, "load_distance", world.loadDistance);
        world.loadEverything = arguments.value("load_everything", world.loadEverything);
        scene->setWorldSettings(world);

        const engine::WorldSettings& changed = scene->getWorldSettings();
        return toResult({{"load_distance", toNumber(changed.loadDistance)}, {"load_everything", changed.loadEverything}});
    }

    static ToolResult changeWorld(Editor& editor, const nlohmann::json& arguments, bool loads)
    {
        if(editor.isPlaying())
            return ToolResult::error("The editor is playing the scene, cells can only be loaded and unloaded after it stops");

        SceneDocument& document = editor.getDocument();
        const std::vector<CellPlace> places = choosePlaces(editor, arguments);
        math::Vec3 viewer(0.0f);
        read(arguments, "center", viewer);

        if(loads)
            document.loadCells(places, viewer);
        else
            document.unloadCells(places);

        return ToolResult::deferred([&editor, places, loads]() -> std::optional<ToolResult>
        {
            const engine::WorldCells& cells = editor.getDocument().getCells();

            if(cells.isBusy())
                return std::nullopt;

            const CellState wanted = loads ? CellState::Loaded : CellState::Unloaded;
            const auto reached = std::ranges::count_if(places, [&](const CellPlace& place) { return cells.getState(place) == wanted; });
            nlohmann::json result = {{"matches", places.size()}, {loads ? "loaded" : "unloaded", reached}};

            if(!cells.getRefused().empty())
                result["stay_loaded_because_of_unsaved_changes"] = toNames(cells.getRefused());

            if(!cells.getDamaged().empty())
                result["could_not_be_read"] = toNames(cells.getDamaged());

            return toResult(result);
        });
    }

    void addWorldTools(ToolRegistry& tools, Editor& editor)
    {
        tools.add({
            .name = "world_get",
            .description = "The cells of the saved scene: squares of 128 x 128 metres on the ground that can be loaded and unloaded one by one. Every cell has its state, middle [x, z], number of objects and models and its bounds. Objects outside the cells are always loaded: sun, sky, cameras, light probes and everything with \"Always loaded\". A scene that was never saved has no cells. While playing the states are those of the game, which loads the cells around its camera up to load_distance and takes them out of memory behind it. Cells that are not loaded show a simple far version: one mesh per cell, made after a scene is opened or saved. far_versions counts them, megabytes is the video memory of their meshes. Their tick box is in the World Map panel, their quality is the setting far_detail.",
            .inputSchema = R"({
                "type": "object",
                "properties": {
                    "center": {"type": "array", "items": {"type": "number"}, "minItems": 3, "maxItems": 3, "description": "Only cells around this position, in metres. Needs radius"},
                    "radius": {"type": "number", "minimum": 0, "description": "Metres on the ground"},
                    "limit": {"type": "integer", "minimum": 0, "description": "Most cells to list, default 100"}
                }
            })",
            .run = [&](const nlohmann::json& arguments)
            {
                return describeWorld(editor, arguments);
            }
        });

        tools.add({
            .name = "world_load",
            .description = "Load the cells of the scene around a position, or all of them, and wait until their objects and models are there. The camera stays where it is, move it with camera_set. Scenes up to 1 km wide are loaded completely when they are opened, bigger ones only around the last place. Refused while playing.",
            .inputSchema = R"({
                "type": "object",
                "properties": {
                    "center": {"type": "array", "items": {"type": "number"}, "minItems": 3, "maxItems": 3, "description": "Metres"},
                    "radius": {"type": "number", "minimum": 0, "description": "Metres on the ground. Every cell that this circle touches is loaded"},
                    "all": {"type": "boolean", "description": "True loads every cell"}
                }
            })",
            .run = [&](const nlohmann::json& arguments)
            {
                return changeWorld(editor, arguments, true);
            }
        });

        tools.add({
            .name = "world_unload",
            .description = "Take the cells around a position, or all of them, out of memory. Nothing is lost: saving the scene keeps the files of unloaded cells. Cells with unsaved changes stay loaded and are listed in the answer. Undo steps of objects that are gone are removed. Refused while playing.",
            .inputSchema = R"({
                "type": "object",
                "properties": {
                    "center": {"type": "array", "items": {"type": "number"}, "minItems": 3, "maxItems": 3, "description": "Metres"},
                    "radius": {"type": "number", "minimum": 0, "description": "Metres on the ground. Every cell that this circle touches is unloaded"},
                    "all": {"type": "boolean", "description": "True unloads every cell"}
                }
            })",
            .run = [&](const nlohmann::json& arguments)
            {
                return changeWorld(editor, arguments, false);
            }
        });

        tools.add({
            .name = "world_set",
            .description = "How much of the scene Play and the finished game keep loaded. Saved in the scene, so save it afterwards. The setting world_distance lowers the load distance for slower computers. Does not load or unload anything in the editor. Refused while playing.",
            .inputSchema = R"({
                "type": "object",
                "properties": {
                    "load_distance": {"type": "number", "minimum": 32, "maximum": 100000, "description": "Metres around the camera of the game, 256 in a new scene. Every cell that this circle touches is loaded"},
                    "load_everything": {"type": "boolean", "description": "True loads the whole world at the start and keeps it. Only for worlds that fit into memory"}
                }
            })",
            .run = [&](const nlohmann::json& arguments)
            {
                return setWorld(editor, arguments);
            }
        });
    }
} //namespace vlx::editor::tools
