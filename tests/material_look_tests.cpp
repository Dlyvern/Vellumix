#include "material_look.hpp"

#include <doctest/doctest.h>

#include <array>
#include <string_view>
#include <vector>

namespace vlx::tests
{
    using engine::MaterialGpuData;
    using engine::MaterialLook;
    using engine::assets::AlphaMode;

    static MaterialGpuData makeLeaf()
    {
        MaterialGpuData leaf;
        leaf.baseColorTexture = 7;
        leaf.normalTexture = 8;
        leaf.roughness = 0.4f;
        return leaf;
    }

    TEST_CASE("Material look: a texture that only gets sharper does not change how the material looks")
    {
        const std::array<MaterialLook::Texture, 4> textures{{{11}, {12}, {}, {}}};
        const MaterialLook blurry = MaterialLook::make(makeLeaf(), AlphaMode::Mask, textures);

        MaterialGpuData sharpLeaf = makeLeaf();
        sharpLeaf.baseColorTexture = 230;
        const MaterialLook sharp = MaterialLook::make(sharpLeaf, AlphaMode::Mask, textures);

        CHECK(sharp.looksLike(blurry));
        CHECK_FALSE(sharp.usesSameTextures(blurry));
        CHECK(blurry.usesSameTextures(blurry));
    }

    TEST_CASE("Material look: another picture, color, kind or tiling changes how the material looks")
    {
        const std::array<MaterialLook::Texture, 4> textures{{{11}, {12}, {}, {}}};
        const MaterialLook look = MaterialLook::make(makeLeaf(), AlphaMode::Mask, textures);

        CHECK(MaterialLook::make(makeLeaf(), AlphaMode::Mask, textures).looksLike(look));

        CHECK_FALSE(MaterialLook::make(makeLeaf(), AlphaMode::Mask, {{{99}, {12}, {}, {}}}).looksLike(look));
        CHECK_FALSE(MaterialLook::make(makeLeaf(), AlphaMode::Opaque, textures).looksLike(look));
        CHECK_FALSE(MaterialLook::make(makeLeaf(), AlphaMode::Translucent, textures).looksLike(look));
        CHECK_FALSE(MaterialLook::make(makeLeaf(), AlphaMode::Mask, {{{11, gpu::TextureTiling::Off}, {12}, {}, {}}}).looksLike(look));

        MaterialGpuData red = makeLeaf();
        red.baseColorFactor = {1.0f, 0.0f, 0.0f, 1.0f};
        CHECK_FALSE(MaterialLook::make(red, AlphaMode::Mask, textures).looksLike(look));

        MaterialGpuData repeated = makeLeaf();
        repeated.repeat = {2.0f, 2.0f};
        CHECK_FALSE(MaterialLook::make(repeated, AlphaMode::Mask, textures).looksLike(look));

        MaterialGpuData fluttering = makeLeaf();
        fluttering.flutter = 1.0f;
        CHECK(MaterialLook::make(fluttering, AlphaMode::Mask, textures).looksLike(look));
    }

    TEST_CASE("Material look: other boxes or other values in them change how the material looks")
    {
        using Box = MaterialLook::Box;

        const MaterialLook normal = MaterialLook::make(makeLeaf(), AlphaMode::Opaque, {});

        const auto makeLook = [&normal](std::string_view setup, const std::vector<Box>& boxes)
        {
            MaterialLook look = normal;
            look.addBoxes(setup, boxes);
            return look;
        };

        const Box red{.value = {1.0f, 0.0f, 0.0f}};
        const Box dirt{.texture = {21}};
        const MaterialLook look = makeLook("mix", {red, dirt});

        CHECK(makeLook("mix", {red, dirt}).looksLike(look));
        CHECK_FALSE(look.looksLike(normal));
        CHECK_FALSE(makeLook("add", {red, dirt}).looksLike(look));
        CHECK_FALSE(makeLook("mix", {dirt, red}).looksLike(look));
        CHECK_FALSE(makeLook("mix", {{.value = {0.0f, 1.0f, 0.0f}}, dirt}).looksLike(look));
        CHECK_FALSE(makeLook("mix", {red, {.texture = {22}}}).looksLike(look));
        CHECK_FALSE(makeLook("mix", {red, {.texture = {21, gpu::TextureTiling::Off}}}).looksLike(look));
    }
} //namespace vlx::tests
