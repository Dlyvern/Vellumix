#ifndef VLX_ENGINE_SAVED_LIGHT_HPP
#define VLX_ENGINE_SAVED_LIGHT_HPP

#include "engine/assets/asset_database.hpp"
#include "engine/assets/asset_id.hpp"

#include <cstdint>
#include <filesystem>
#include <vector>

namespace vlx::engine
{
    struct SavedLight
    {
        enum class State
        {
            NoProbes,
            Missing,
            Outdated,
            Ready
        };

        enum class Coverage
        {
            NeverFilled,
            SceneChanged,
            PlacesMissing,
            Complete
        };

        State state{State::NoProbes};
        Coverage coverage{Coverage::NeverFilled};
        uint32_t placeCount{0};
        uint32_t neededCount{0};
        uint32_t missingCount{0};
        uint64_t bytes{0};
        std::filesystem::path folder;
        std::vector<std::filesystem::path> files;

        static SavedLight find(const assets::AssetDatabase& database, assets::AssetId scene);
    };
} //namespace vlx::engine

#endif //VLX_ENGINE_SAVED_LIGHT_HPP
