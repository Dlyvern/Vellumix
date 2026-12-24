#include "engine/assets/model_data.hpp"

#include "assets/fbx_loader.hpp"

#include "vellumix/core/log.hpp"

#include <algorithm>
#include <array>
#include <cctype>
#include <chrono>

namespace vlx::engine::assets
{
    namespace
    {
        constexpr std::array<std::string_view, 1> k_modelExtensions{".fbx"};

        std::string lowerExtension(const std::filesystem::path& path)
        {
            std::string ext = path.extension().string();
            std::transform(ext.begin(), ext.end(), ext.begin(), [](unsigned char c)
            {
                return static_cast<char>(std::tolower(c));
            });
            return ext;
        }
    } //namespace

    uint64_t ModelData::getVertexCount() const
    {
        uint64_t count = 0;
        for(const MeshInstance& instance : instances)
        {
            count += meshes[instance.meshIndex].vertices.size();
        }
        return count;
    }

    uint64_t ModelData::getTriangleCount() const
    {
        uint64_t count = 0;
        for(const MeshInstance& instance : instances)
        {
            count += meshes[instance.meshIndex].indices.size() / 3;
        }
        return count;
    }

    bool loadModel(const std::filesystem::path& path, ModelData& out)
    {
        std::string ext = lowerExtension(path);
        auto start = std::chrono::steady_clock::now();

        bool loaded = false;
        if(ext == ".fbx")
        {
            loaded = loadFbx(path, out);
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
