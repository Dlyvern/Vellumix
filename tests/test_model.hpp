#ifndef VLX_TESTS_TEST_MODEL_HPP
#define VLX_TESTS_TEST_MODEL_HPP

#include "tools/base64.hpp"

#include <cstddef>
#include <cstdint>
#include <format>
#include <string>
#include <vector>

namespace vlx::tests
{
    struct TestTexture
    {
        std::string path;
        std::string embedded;
    };

    inline std::string makeModel(const std::vector<TestTexture>& textures, const std::vector<std::string>& materials = {})
    {
        constexpr int k_firstMaterial = 300;
        constexpr int k_firstTexture = 1000;
        constexpr int k_firstVideo = 2000;

        std::string objects;
        std::string connections;

        for(size_t i = 0; i < materials.size(); ++i)
        {
            objects += std::format("Material: {}, \"Material::{}\", \"\" {{\n Version: 102\n ShadingModel: \"phong\"\n}}\n", k_firstMaterial + i, materials[i]);
            connections += std::format("C: \"OO\",{},200\nC: \"OP\",{},{},\"DiffuseColor\"\n", k_firstMaterial + i, k_firstTexture + i, k_firstMaterial + i);
        }

        for(size_t i = 0; i < textures.size(); ++i)
        {
            const TestTexture& texture = textures[i];
            const size_t textureId = k_firstTexture + i;
            const size_t videoId = k_firstVideo + i;
            const std::string files = std::format("FileName: \"{0}\"\n RelativeFilename: \"{0}\"\n", texture.path);

            objects += std::format("Texture: {}, \"Texture::Test\", \"\" {{\n Type: \"TextureVideoClip\"\n {}}}\n", textureId, files);

            if(texture.embedded.empty())
                continue;

            const auto* bytes = reinterpret_cast<const uint8_t*>(texture.embedded.data());
            const std::string content = editor::tools::encodeBase64({bytes, texture.embedded.size()});

            objects += std::format("Video: {}, \"Video::Test\", \"Clip\" {{\n Type: \"Clip\"\n {} Content: ,\n \"{}\"\n}}\n", videoId, files, content);
            connections += std::format("C: \"OO\",{},{}\n", videoId, textureId);
        }

        return std::format(R"(; FBX 7.4.0 project file
FBXHeaderExtension:  {{
 FBXVersion: 7400
}}
Objects:  {{
Geometry: 100, "Geometry::Quad", "Mesh" {{
 Vertices: *12 {{
  a: 0,0,0,1,0,0,1,1,0,0,1,0
 }}
 PolygonVertexIndex: *4 {{
  a: 0,1,2,-4
 }}
}}
Model: 200, "Model::Quad", "Mesh" {{
 Version: 232
}}
{}}}
Connections:  {{
C: "OO",200,0
C: "OO",100,200
{}}}
)", objects, connections);
    }
} //namespace vlx::tests

#endif //VLX_TESTS_TEST_MODEL_HPP
