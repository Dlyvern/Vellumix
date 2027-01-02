#ifndef VLX_ENGINE_FAR_MESHES_HPP
#define VLX_ENGINE_FAR_MESHES_HPP

#include "far/far_object.hpp"

#include "assets/model_cache.hpp"

#include "engine/assets/asset_id.hpp"
#include "engine/assets/model_data.hpp"

#include "vellumix/math/aabb.hpp"
#include "vellumix/math/math.hpp"

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

namespace vlx::engine
{
    class FarMeshes
    {
    public:
        using Scales = std::unordered_map<std::string, std::set<float>>;

        struct MaterialSurface
        {
            std::string material;
            const assets::MeshData* surface{nullptr};
        };

        static float findScale(const math::Mat4& matrix);

        void addPrimitive(Primitive primitive, float scale);
        bool addModel(const assets::ModelCache& cache, const assets::ModelCacheKey& key, const Scales& scales, const std::atomic<bool>& cancelled);
        void addModel(assets::AssetId id, const assets::ModelData& model, const Scales& scales);
        void removeModel(assets::AssetId id);
        bool hasModel(assets::AssetId id) const;

        std::optional<math::AABB> findBounds(const FarObject& object) const;
        std::vector<MaterialSurface> findSurfaces(const FarObject& object) const;

    private:
        struct Part
        {
            uint32_t material{assets::MeshPart::k_noMaterial};
            std::map<float, assets::MeshData> surfaces;
        };

        struct Mesh
        {
            math::AABB bounds;
            std::vector<Part> parts;
        };

        struct Model
        {
            std::unordered_map<std::string, Mesh> meshes;
            std::vector<std::string> materials;
        };

        static float roundUp(float scale);
        static size_t chooseLevel(const assets::MeshPart& part, float scale);
        static bool isTooSmall(const math::AABB& bounds, float scale);
        static Mesh readMesh(const assets::PackedMesh& mesh, const std::set<float>& scales);
        static assets::MeshData makeSurface(const assets::PackedMesh& mesh, const assets::MeshPart& part, float scale);
        static assets::MeshData readSurface(const assets::PackedMesh& mesh, uint32_t indexOffset, uint32_t indexCount);
        static std::vector<uint32_t> findBorder(const assets::MeshData& surface);
        static bool isLoose(const assets::MeshData& surface);

        const Model* findModel(const FarObject& object) const;
        static const Mesh* findMesh(const Model& model, const FarObject& object);

        std::unordered_map<assets::AssetId, Model> m_models;
        std::map<std::pair<Primitive, float>, Model> m_primitives;
    };
} //namespace vlx::engine

#endif //VLX_ENGINE_FAR_MESHES_HPP
