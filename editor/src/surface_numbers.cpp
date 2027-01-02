#include "surface_numbers.hpp"

#include <algorithm>
#include <string_view>

namespace vlx::editor
{
    using engine::assets::MaterialFile;
    using engine::assets::SurfaceInput;

    struct SurfaceShare
    {
        std::string_view label;
        float MaterialFile::* value{nullptr};
    };

    static std::optional<SurfaceShare> findShare(SurfaceInput input)
    {
        switch(input)
        {
            case SurfaceInput::Roughness: return SurfaceShare{"Change Roughness", &MaterialFile::roughness};
            case SurfaceInput::Metallic: return SurfaceShare{"Change Metallic", &MaterialFile::metallic};
            case SurfaceInput::Occlusion: return SurfaceShare{"Change Occlusion", &MaterialFile::occlusion};
            case SurfaceInput::Subsurface: return SurfaceShare{"Change Subsurface", &MaterialFile::subsurface};
            case SurfaceInput::Opacity: return SurfaceShare{"Change Opacity", &MaterialFile::opacity};
            default: return std::nullopt;
        }
    }

    bool isSurfaceInputUsed(const MaterialFile& material, SurfaceInput input)
    {
        const bool isDecal = material.surface == engine::assets::AlphaMode::Decal;

        switch(input)
        {
            case SurfaceInput::Opacity: return isDecal || material.surface == engine::assets::AlphaMode::Translucent;
            case SurfaceInput::Glow: return !isDecal || material.decalChanges.glow;
            case SurfaceInput::Subsurface: return !isDecal;
            case SurfaceInput::CutOut: return material.surface == engine::assets::AlphaMode::Mask;
            default: return true;
        }
    }

    std::optional<ui::NodeNumber> findSurfaceNumber(const MaterialDocument& document, SurfaceInput input)
    {
        constexpr float k_glowSpeed = 0.01f;

        if(input == SurfaceInput::Glow)
        {
            const float strength = document.getGlow().strength;
            return ui::NodeNumber{.value = strength, .max = MaterialDocument::Glow::k_strongest, .speed = std::max(strength, 1.0f) * k_glowSpeed};
        }

        const std::optional<SurfaceShare> share = findShare(input);
        return share ? std::optional(ui::NodeNumber{.value = document.getMaterial().*share->value}) : std::nullopt;
    }

    void changeSurfaceNumber(MaterialDocument& document, SurfaceInput input, float number)
    {
        if(input == SurfaceInput::Glow)
        {
            document.setGlow({document.getGlow().color, number});
            return;
        }

        const std::optional<SurfaceShare> share = findShare(input);

        if(!share)
            return;

        MaterialFile material = document.getMaterial();
        material.*share->value = number;
        document.change(share->label, material);
    }
} //namespace vlx::editor
