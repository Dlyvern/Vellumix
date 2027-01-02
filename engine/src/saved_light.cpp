#include "engine/saved_light.hpp"

#include "engine/components/light_probes.hpp"

#include "probe_file.hpp"
#include "probe_fill_result.hpp"
#include "probe_index.hpp"

#include "vellumix/core/log.hpp"
#include "vellumix/core/path.hpp"

#include <nlohmann/json.hpp>

#include <exception>
#include <fstream>
#include <optional>

namespace vlx::engine
{
    static std::optional<components::LightProbes> findLightProbes(const std::filesystem::path& scene)
    {
        try
        {
            std::ifstream stream(scene);
            const nlohmann::json json = nlohmann::json::parse(stream);

            for(const nlohmann::json& entity : json.at("entities"))
            {
                const auto found = entity.find("lightProbes");

                if(found == entity.end())
                    continue;

                components::LightProbes probes;
                probes.spacing = found->value("spacing", probes.spacing);
                probes.detail = found->value("detail", probes.detail);
                return probes;
            }
        }
        catch(const std::exception& error)
        {
            VLX_ERROR("Failed to read scene {}: {}", core::toUtf8(scene), error.what());
        }

        return std::nullopt;
    }

    SavedLight SavedLight::find(const assets::AssetDatabase& database, assets::AssetId scene)
    {
        SavedLight light;
        const std::optional<std::filesystem::path> path = database.findPath(scene);
        const std::optional<components::LightProbes> probes = path ? findLightProbes(*path) : std::nullopt;

        if(!probes)
            return light;

        const ProbeFile file(database.getCacheDirectory(), scene);
        const std::optional<ProbeIndex> index = file.readIndex();
        light.state = State::Missing;

        if(!index || index->getPhotoCount() == 0)
            return light;

        const ProbeKind& kind = index->getKind();
        light.state = kind.spacing == probes->spacing && kind.detail == probes->detail ? State::Ready : State::Outdated;

        if(light.state == State::Outdated)
            return light;

        light.placeCount = index->getPhotoCount();
        light.bytes = index->getBytes();
        light.folder = file.getFolder();
        light.files.push_back(file.getIndexPath());

        for(const auto& [block, content] : index->getBlocks())
        {
            light.files.push_back(file.getPhotoPath(kind, block));

            if(content.lights.any())
                light.files.push_back(file.getLightPath(kind, block));
        }

        const std::optional<ProbeFillResult> fill = file.readFill();

        if(!fill || fill->kind != kind)
            return light;

        light.neededCount = fill->getPlaceCount();
        light.missingCount = fill->countMissing(*index);

        if(fill->scene != index->getScene().flatten())
            light.coverage = Coverage::SceneChanged;
        else
            light.coverage = light.missingCount > 0 ? Coverage::PlacesMissing : Coverage::Complete;

        return light;
    }
} //namespace vlx::engine
