#include "pack/pack_scene.hpp"

#include "assets/asset_json.hpp"
#include "scene_cells.hpp"
#include "scene_folder.hpp"

#include "engine/assets/material_file.hpp"
#include "engine/assets/model_data.hpp"

#include "vellumix/core/log.hpp"
#include "vellumix/core/path.hpp"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <exception>
#include <unordered_set>
#include <utility>

namespace vlx::engine
{
    std::optional<PackScene> PackScene::read(const std::filesystem::path& scene, const assets::AssetDatabase& database)
    {
        PackScene result;
        std::unordered_set<assets::AssetId> known;
        std::unordered_set<std::string> missing;

        const auto addAsset = [&](nlohmann::json& json)
        {
            const std::optional<assets::AssetReference> reference = assets::readReference(json);
            const std::optional<std::filesystem::path> path = reference ? database.findPath(*reference) : std::nullopt;
            const std::optional<assets::AssetId> id = path ? database.findId(*path) : std::nullopt;

            json.erase("lastPath");

            if(!id || (!assets::isSupportedModel(*path) && path->extension() != assets::k_materialExtension))
            {
                if(reference)
                    missing.insert(reference->lastPath.empty() ? reference->asset.toString() : reference->lastPath);

                return;
            }

            json["asset"] = id->toString();

            if(known.insert(*id).second)
                result.models.push_back(*id);
        };

        const auto hasText = [](const nlohmann::json& json, const char* key)
        {
            const auto found = json.find(key);
            return found != json.end() && found->is_string();
        };

        const auto addAssets = [&](const auto& next, nlohmann::json& json) -> void
        {
            if(json.is_object() && (hasText(json, "asset") || hasText(json, "lastPath")))
                addAsset(json);

            if(json.is_structured())
            {
                for(nlohmann::json& child : json)
                    next(next, child);
            }
        };

        try
        {
            const SceneFolder folder(scene);
            SceneFolder::Main main = folder.readMain();
            nlohmann::json& entities = main.json.at("entities");

            if(!main.unknown.is_null())
            {
                for(nlohmann::json& entity : main.unknown.at("entities"))
                    entities.push_back(std::move(entity));
            }

            addAssets(addAssets, entities);
            result.hasCamera = std::ranges::any_of(entities, [](const nlohmann::json& entity) { return entity.contains("camera"); });
            result.loadsEverything = SceneCells::arrange(main.json).world.loadEverything;
            result.text = main.json.dump();

            std::vector<CellPlace> places;

            for(const auto& [place, info] : main.cells)
                places.push_back(place);

            std::vector<nlohmann::json> cells = folder.readCells(main, places);

            for(size_t i = 0; i < places.size(); ++i)
            {
                addAssets(addAssets, cells[i].at("entities"));
                result.cells.emplace(places[i], Cell{cells[i].dump(), main.cells.at(places[i])});
            }
        }
        catch(const std::exception& error)
        {
            VLX_ERROR("Failed to read scene {}: {}", core::toUtf8(scene), error.what());
            return std::nullopt;
        }

        for(const std::string& asset : missing)
            VLX_WARN("The game gets no {}, the scene {} uses it but it is not in the project", asset, core::toUtf8(scene.stem()));

        result.missingCount = missing.size();
        return result;
    }
} //namespace vlx::engine
