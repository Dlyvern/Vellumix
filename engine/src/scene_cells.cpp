#include "scene_cells.hpp"

#include "engine/map_tile.hpp"

#include "vellumix/core/log.hpp"

#include <algorithm>
#include <array>
#include <cstdint>
#include <functional>
#include <iterator>
#include <map>
#include <numeric>
#include <set>
#include <stdexcept>
#include <string>
#include <unordered_map>
#include <utility>

namespace vlx::engine
{
    size_t ArrangedScene::countOrphans() const
    {
        return static_cast<size_t>(std::ranges::count_if(objects, [](const ArrangedObject& object) { return object.parentId && !object.parent; }));
    }

    SceneText SceneCells::split(std::span<SceneObject> objects, const Places& places, std::optional<size_t> activeCamera, const WorldSettings& world)
    {
        struct Cell
        {
            explicit Cell(const CellPlace& place) : tile(place)
            {

            }

            nlohmann::json entities = nlohmann::json::array();
            std::set<uint64_t> models;
            std::set<uint64_t> groups;
            MapTile tile;
            CellText text;
        };

        nlohmann::json mainEntities = nlohmann::json::array();
        std::map<CellPlace, Cell> cells;

        for(size_t i = 0; i < objects.size(); ++i)
        {
            SceneObject& object = objects[i];
            const std::optional<CellPlace>& place = places.cells[i];
            const bool hasSiblingsElsewhere = !object.parent || (places.isSplit[*object.parent] && !places.cells[*object.parent]);

            object.json["id"] = object.saved.id.toString();

            if(object.parent)
                object.json["parent"] = objects[*object.parent].saved.id.toString();

            if(hasSiblingsElsewhere)
                object.json["order"] = object.saved.order;

            if(!place)
            {
                mainEntities.push_back(std::move(object.json));
                continue;
            }

            Cell& cell = cells.try_emplace(*place, *place).first->second;
            CellInfo& info = cell.text.info;
            const bool isFirst = cell.entities.empty();
            info.bounds = isFirst ? object.bounds : math::merge(info.bounds, object.bounds);
            cell.text.knowsBounds = cell.text.knowsBounds && object.knowsBounds;
            ++info.objectCount;
            cell.entities.push_back(std::move(object.json));

            if(hasSiblingsElsewhere)
                info.lastOrder = isFirst ? object.saved.order : std::max(info.lastOrder, object.saved.order);

            if(hasSiblingsElsewhere && object.parent)
                cell.groups.insert(objects[*object.parent].saved.id.value);

            if(object.model)
                cell.models.insert(object.model->value);

            if(object.shape)
                cell.tile.add(*object.shape);
        }

        SceneText text;
        nlohmann::json main = {{"formatVersion", k_formatVersion}, {"entities", std::move(mainEntities)}};

        if(activeCamera)
            main["activeCamera"] = objects[*activeCamera].saved.id.toString();

        if(world != WorldSettings{})
            main["world"] = {{"loadDistance", world.loadDistance}, {"loadEverything", world.loadEverything}};

        text.main = main.dump(4);

        for(auto& [place, cell] : cells)
        {
            const nlohmann::json json = {{"formatVersion", k_formatVersion}, {"entities", std::move(cell.entities)}};
            cell.text.text = json.dump(4);

            CellInfo& info = cell.text.info;
            info.heights = cell.tile.toText(info.bounds);
            std::ranges::transform(cell.models, std::back_inserter(info.models), [](uint64_t id) { return assets::AssetId{id}; });
            std::ranges::transform(cell.groups, std::back_inserter(info.groups.emplace()), [](uint64_t id) { return assets::AssetId{id}; });

            text.cells.emplace(place, std::move(cell.text));
        }

        return text;
    }

    ArrangedScene SceneCells::arrange(const nlohmann::json& scene)
    {
        const std::array parts{&scene};
        return arrangeParts(parts);
    }

    ArrangedScene SceneCells::arrangeParts(std::span<const nlohmann::json* const> parts)
    {
        if(parts.size() == 1 && parts.front()->at("formatVersion").get<int>() == k_oneFileVersion)
            return arrangeOneFile(*parts.front());

        struct Found
        {
            const nlohmann::json* json{nullptr};
            size_t part{0};
            assets::AssetId id;
            std::optional<double> order;
            std::optional<assets::AssetId> parent;
            std::vector<size_t> children;
        };

        const auto readId = [](const nlohmann::json& json)
        {
            const std::optional<assets::AssetId> id = assets::AssetId::fromString(json.get<std::string>());
            return id ? *id : throw std::invalid_argument("invalid object id");
        };

        std::vector<Found> found;
        std::unordered_map<assets::AssetId, size_t> numbers;
        size_t repeatedCount = 0;

        for(size_t part = 0; part < parts.size(); ++part)
        {
            for(const nlohmann::json& json : parts[part]->at("entities"))
            {
                const assets::AssetId id = readId(json.at("id"));

                if(!numbers.try_emplace(id, found.size()).second)
                {
                    ++repeatedCount;
                    continue;
                }

                const auto order = json.find("order");
                const auto parent = json.find("parent");
                const auto orderValue = order != json.end() ? std::optional(order->get<double>()) : std::nullopt;
                const auto parentId = parent != json.end() ? std::optional(readId(*parent)) : std::nullopt;
                found.push_back({&json, part, id, orderValue, parentId, {}});
            }
        }

        std::vector<size_t> roots;

        for(size_t i = 0; i < found.size(); ++i)
        {
            const auto number = found[i].parent ? numbers.find(*found[i].parent) : numbers.end();
            std::vector<size_t>& siblings = number != numbers.end() ? found[number->second].children : roots;
            siblings.push_back(i);
        }

        struct Waiting
        {
            size_t number{0};
            std::optional<size_t> parent;
            double order{0.0};
        };

        std::vector<Waiting> waiting;

        const auto addSiblings = [&](std::vector<size_t>& siblings, std::optional<size_t> parent)
        {
            std::ranges::stable_sort(siblings, {}, [&](size_t number) { return found[number].order.value_or(0.0); });

            for(size_t i = siblings.size(); i-- > 0;)
                waiting.push_back({siblings[i], parent, found[siblings[i]].order.value_or(static_cast<double>(i))});
        };

        ArrangedScene arranged;
        std::unordered_map<assets::AssetId, size_t> places;
        arranged.objects.reserve(found.size());
        addSiblings(roots, std::nullopt);

        while(!waiting.empty())
        {
            const Waiting next = waiting.back();
            waiting.pop_back();

            Found& object = found[next.number];
            const size_t place = arranged.objects.size();
            places.emplace(object.id, place);
            arranged.objects.push_back({object.json, object.part, next.parent, object.parent, components::SavedObject{object.id, next.order}});
            addSiblings(object.children, place);
        }

        if(arranged.objects.size() != found.size())
            throw std::invalid_argument("some objects are inside of each other");

        const auto withCamera = std::ranges::find_if(parts, [](const nlohmann::json* part) { return part->contains("activeCamera"); });

        if(withCamera != parts.end())
        {
            if(const auto place = places.find(readId((*withCamera)->at("activeCamera"))); place != places.end())
                arranged.activeCamera = place->second;
        }

        const auto withWorld = std::ranges::find_if(parts, [](const nlohmann::json* part) { return part->contains("world"); });

        if(withWorld != parts.end())
            arranged.world = readWorld(**withWorld);

        if(repeatedCount > 0)
            VLX_WARN("{} objects are in the scene files twice, only the first one of each is used", repeatedCount);

        return arranged;
    }

    std::vector<bool> SceneCells::findSplit(const ArrangedScene& scene)
    {
        const size_t count = scene.objects.size();
        std::vector<bool> hasChildren(count);
        std::vector<bool> isSplit(count);

        for(const ArrangedObject& object : scene.objects)
        {
            if(object.parent)
                hasChildren[*object.parent] = true;
        }

        for(size_t i = 0; i < count; ++i)
        {
            const ArrangedObject& object = scene.objects[i];
            const bool isTop = !object.parent || isSplit[*object.parent];
            isSplit[i] = isTop && hasChildren[i] && isGroup(*object.json);
        }

        return isSplit;
    }

    WorldSettings SceneCells::readWorld(const nlohmann::json& scene)
    {
        const nlohmann::json& json = scene.at("world");
        WorldSettings world;
        world.loadDistance = json.value("loadDistance", world.loadDistance);
        world.loadEverything = json.value("loadEverything", world.loadEverything);
        return world;
    }

    ArrangedScene SceneCells::arrangeOneFile(const nlohmann::json& scene)
    {
        ArrangedScene arranged;

        for(const nlohmann::json& json : scene.at("entities"))
        {
            ArrangedObject object{.json = &json};

            if(const auto parent = json.find("parent"); parent != json.end())
                object.parent = parent->get<size_t>();

            if(object.parent && *object.parent >= arranged.objects.size())
                throw std::invalid_argument("an object is written before its parent");

            arranged.objects.push_back(object);
        }

        if(const auto camera = scene.find("activeCamera"); camera != scene.end())
            arranged.activeCamera = camera->get<size_t>();

        if(arranged.activeCamera && *arranged.activeCamera >= arranged.objects.size())
            throw std::invalid_argument("the active camera is missing");

        return arranged;
    }

    std::vector<double> SceneCells::findOrders(std::span<const std::optional<double>> orders, double lastOrder)
    {
        std::vector<size_t> lastOfLength;
        std::vector<std::optional<size_t>> before(orders.size());

        for(size_t i = 0; i < orders.size(); ++i)
        {
            if(!orders[i])
                continue;

            const auto place = std::ranges::lower_bound(lastOfLength, *orders[i], {}, [&](size_t last) { return *orders[last]; });
            const auto length = static_cast<size_t>(place - lastOfLength.begin());

            if(length > 0)
                before[i] = lastOfLength[length - 1];

            if(length == lastOfLength.size())
                lastOfLength.push_back(i);
            else
                lastOfLength[length] = i;
        }

        std::vector<bool> isKept(orders.size());

        for(std::optional<size_t> i = lastOfLength.empty() ? std::nullopt : std::optional(lastOfLength.back()); i; i = before[*i])
            isKept[*i] = true;

        std::vector<double> result(orders.size());

        for(size_t first = 0; first < orders.size();)
        {
            if(isKept[first])
            {
                result[first] = *orders[first];
                ++first;
                continue;
            }

            size_t end = first;

            while(end < orders.size() && !isKept[end])
                ++end;

            const auto gap = static_cast<double>(end - first + 1);
            const bool hasEnd = end < orders.size();
            const double before = first > 0 ? result[first - 1] : hasEnd ? *orders[end] - gap : -1.0;
            const double start = hasEnd ? before : std::max(before, lastOrder);
            const double step = hasEnd ? (*orders[end] - start) / gap : 1.0;

            for(size_t i = first; i < end; ++i)
                result[i] = start + step * static_cast<double>(i - first + 1);

            first = end;
        }

        if(std::ranges::adjacent_find(result, std::greater_equal<>{}) != result.end())
            std::iota(result.begin(), result.end(), 0.0);

        return result;
    }

    bool SceneCells::isGroup(const nlohmann::json& object)
    {
        constexpr std::array k_parts{"name", "transform", "id", "parent", "order"};
        return object.size() == static_cast<size_t>(std::ranges::count_if(k_parts, [&](const char* part) { return object.contains(part); }));
    }

    bool SceneCells::isAlwaysLoaded(const nlohmann::json& object)
    {
        constexpr std::array k_components{"alwaysLoaded", "camera", "directionalLight", "fog", "lightProbes", "postProcessVolume", "sky", "terrain", "terrainShape", "wind"};
        return std::ranges::any_of(k_components, [&](const char* component) { return object.contains(component); });
    }

    SceneCells::Places SceneCells::findPlaces(std::span<const SceneObject> objects, const std::unordered_set<assets::AssetId>& keptGroups)
    {
        const size_t count = objects.size();
        std::vector<bool> hasChildren(count);

        for(const SceneObject& object : objects)
        {
            if(object.parent)
                hasChildren[*object.parent] = true;
        }

        Places places{std::vector<std::optional<CellPlace>>(count), std::vector<bool>(count)};
        std::vector<size_t> tops(count);
        std::vector<bool> staysLoaded(count);
        std::vector<bool> isSpread(count);

        for(size_t i = 0; i < count; ++i)
        {
            const SceneObject& object = objects[i];
            const bool isTop = !object.parent || places.isSplit[*object.parent];
            const bool isKept = keptGroups.contains(object.saved.id);

            tops[i] = isTop ? i : tops[*object.parent];
            places.isSplit[i] = isTop && (hasChildren[i] || isKept) && isGroup(object.json);
            isSpread[i] = places.isSplit[i] && isKept;

            if(isAlwaysLoaded(object.json))
                staysLoaded[tops[i]] = true;
        }

        for(size_t i = 0; i < count; ++i)
        {
            if(tops[i] != i)
                places.cells[i] = places.cells[tops[i]];
            else if(!places.isSplit[i] && !staysLoaded[i])
                places.cells[i] = CellPlace::find(objects[i].position);
        }

        std::vector<bool> hasPlace(count);

        for(size_t i = count; i-- > 0;)
        {
            if(isSpread[i])
                places.cells[i].reset();

            const std::optional<size_t> parent = objects[i].parent;

            if(!parent || !places.isSplit[*parent])
                continue;

            if(!hasPlace[*parent])
            {
                places.cells[*parent] = places.cells[i];
                hasPlace[*parent] = true;
            }
            else if(places.cells[*parent] != places.cells[i])
            {
                isSpread[*parent] = true;
            }
        }

        return places;
    }
} //namespace vlx::engine
