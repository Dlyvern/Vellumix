#ifndef VLX_ENGINE_OBJECT_JSON_HPP
#define VLX_ENGINE_OBJECT_JSON_HPP

#include "engine/asset_store.hpp"
#include "engine/assets/asset_database.hpp"
#include "engine/scene.hpp"

#include <nlohmann/json.hpp>

#include <functional>

namespace vlx::engine
{
    using PrimitiveLoader = std::function<MeshId(Primitive)>;

    nlohmann::json writeObject(Entity entity, const AssetStore& assets, const assets::AssetDatabase& database);
    void readObject(const nlohmann::json& json, Entity entity, const PrimitiveLoader& loadPrimitive);
} //namespace vlx::engine

#endif //VLX_ENGINE_OBJECT_JSON_HPP
