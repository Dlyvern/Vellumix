#include "engine/assets/model_data.hpp"

#include "assets/fbx_loader.hpp"

#include "vellumix/core/log.hpp"
#include "vellumix/core/path.hpp"
#include "vellumix/core/text.hpp"

#include <algorithm>
#include <array>
#include <chrono>

namespace vlx::engine::assets
{
    namespace
    {
        constexpr std::array<std::string_view, 1> k_modelExtensions{".fbx"};

        std::string lowerExtension(const std::filesystem::path& path)
        {
            return core::toLower(core::toUtf8(path.extension()));
        }
    } //namespace

    math::Mat4 VertexGrid::toMatrix() const
    {
        math::Mat4 matrix(1.0f);
        matrix[0][0] = step;
        matrix[1][1] = step;
        matrix[2][2] = step;
        matrix[3] = math::Vec4(origin, 1.0f);
        return matrix;
    }

    uint64_t ModelData::getVertexCount() const
    {
        uint64_t count = 0;
        for(const MeshInstance& instance : instances)
        {
            count += packedMeshes[instance.meshIndex].vertices.size();
        }
        return count;
    }

    uint64_t ModelData::getTriangleCount() const
    {
        uint64_t count = 0;
        for(const MeshInstance& instance : instances)
        {
            for(const MeshPart& part : packedMeshes[instance.meshIndex].parts)
                count += part.indexCount / 3;
        }
        return count;
    }

    bool loadModel(const std::filesystem::path& path, ModelData& out, const std::function<bool(float)>& onProgress)
    {
        std::string ext = lowerExtension(path);
        auto start = std::chrono::steady_clock::now();

        bool loaded = false;
        if(ext == ".fbx")
        {
            loaded = loadFbx(path, out, onProgress);
        }
        else
        {
            VLX_ERROR("Unsupported model format '{}': {}", ext, path.string());
            return false;
        }

        out.loadMs = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
        return loaded;
    }

    std::span<const std::string_view> getSupportedModelExtensions()
    {
        return k_modelExtensions;
    }

    bool isSupportedModel(const std::filesystem::path& path)
    {
        std::string ext = lowerExtension(path);
        return std::find(k_modelExtensions.begin(), k_modelExtensions.end(), ext) != k_modelExtensions.end();
    }

} //namespace vlx::engine::assets
