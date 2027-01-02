#include "material_values.hpp"

#include "surface_numbers.hpp"

#include "vellumix/math/math.hpp"
#include "vellumix/ui/label.hpp"
#include "vellumix/ui/scroll_area.hpp"
#include "vellumix/ui/section.hpp"

#include <algorithm>
#include <filesystem>
#include <utility>

namespace vlx::editor
{
    using engine::assets::AlphaMode;
    using engine::assets::DecalChanges;
    using engine::assets::MaterialFile;

    using engine::assets::ShaderNode;
    using engine::assets::ShaderNodeType;
    using engine::assets::SurfaceInput;

    static constexpr const char* k_timesTexture = " \xC3\x97 texture";
    static constexpr float k_nameWidth = 116.0f;

    MaterialValues::MaterialValues(MaterialDocument& document, engine::assets::AssetDatabase& database, const TexturePictures& pictures, AssetPictures& assetPictures) : m_document(document), m_database(database), m_pictures(pictures), m_assetPictures(assetPictures)
    {
        setLayout({ui::Direction::Column});

        auto& scroll = add<ui::ScrollArea>();
        scroll.setStretch(1.0f);
        m_area = &scroll.getContent();
        m_area->setLayout({ui::Direction::Column});
    }

    void MaterialValues::show(MaterialNode node)
    {
        constexpr float k_gap = 8.0f;

        if(m_content)
            m_content->deleteLater();

        m_lists.clear();
        m_texture = nullptr;
        m_content = &m_area->add<ui::Widget>();
        m_content->setLayout({ui::Direction::Column, k_gap});

        switch(node)
        {
            case MaterialNode::Surface: showSurface(); break;
            case MaterialNode::Color: showColor(); break;
            case MaterialNode::Multiply: showMultiply(); break;
            default: showTexture(node); break;
        }

        update();
    }

    void MaterialValues::update()
    {
        for(PropertyList* list : m_lists)
            list->update();

        if(m_texture)
            m_texture->update();
    }

    void MaterialValues::updatePicker()
    {
        if(m_texture)
            m_texture->updatePicker();
    }

    void MaterialValues::showSurface()
    {
        const auto isCutOut = [this] { return m_document.getMaterial().surface == AlphaMode::Mask; };
        const auto isTranslucent = [this] { return m_document.getMaterial().surface == AlphaMode::Translucent; };
        const auto isDecal = [this] { return m_document.getMaterial().surface == AlphaMode::Decal; };
        const auto isMesh = [isDecal] { return !isDecal(); };

        PropertyList& surface = addSection("Surface");

        surface.addOptions("Surface", {"Solid", "Cut-out", "Translucent", "Decal"},
            [this] { return static_cast<size_t>(m_document.getMaterial().surface); },
            [this](size_t index)
            {
                MaterialFile material = m_document.getMaterial();
                material.setSurface(static_cast<AlphaMode>(index));
                m_document.change("Change Surface", material);
            })
            .describe("Cut-out leaves holes where the color texture is see-through, for example in leaves and fences. Boxes can make the holes too, with the Cut-out input.\nTranslucent lets you look through the whole surface, for example for glass, water and clear plastic.\nDecal is a picture on walls and floors, for example dirt, a poster or a bullet hole. It needs an entity with a Decal component.");

        addShare(surface, "Cut-out below", &MaterialFile::alphaCutoff)
            .describe("Everything in the texture that is more see-through than this becomes a hole.\nWith a line into Cut-out it counts for that line: where it brings less than this, there is a hole.")
            .showIf(isCutOut);

        addShare(surface, "Opacity", &MaterialFile::opacity)
            .describe("How much of the color covers what is behind. 0 = only a clear film that reflects, 1 = nothing shines through.")
            .showIf([this, isTranslucent] { return isTranslucent() && !isJoined(SurfaceInput::Opacity); });

        addShare(surface, "Opacity", &MaterialFile::opacity)
            .describe("How much the decal covers what is under it. 0 = invisible, 1 = covers it completely.\nThe alpha of the color texture gives the decal its shape, both are multiplied.")
            .showIf([this, isDecal] { return isDecal() && !isJoined(SurfaceInput::Opacity); });

        addDecalChange(surface, "Change color", &DecalChanges::color)
            .describe("The color of the decal covers the color of the wall")
            .showIf(isDecal);
        addDecalChange(surface, "Change normal", &DecalChanges::normal)
            .describe("The bumps of the decal replace the bumps of the wall. They come from the normal texture, without one the wall keeps its own.")
            .showIf(isDecal);
        addDecalChange(surface, "Change roughness", &DecalChanges::roughness)
            .describe("The wall gets the roughness, metallic and occlusion of the decal. Off = it shines as before.")
            .showIf(isDecal);
        addDecalChange(surface, "Change glow", &DecalChanges::glow)
            .describe("The decal shines by itself, for example a neon sign or hot metal. Color and strength are below in \"Glow\".\nIt does not light up what is around it, put a lamp next to it for that.")
            .showIf(isDecal);

        surface.addColor("Tint", [this] { return m_document.getMaterial().tint; }, [this](math::Vec3 color) { change("Change Tint", &MaterialFile::tint, color); })
            .describe("The color that light gets on its way through. White is clear glass, green is a green bottle.")
            .showIf(isTranslucent);

        surface.addNumber("Refraction", {.min = engine::assets::k_weakestRefraction, .max = engine::assets::k_strongestRefraction, .speed = 0.01f},
            [this] { return m_document.getMaterial().refraction; },
            [this](float refraction) { change("Change Refraction", &MaterialFile::refraction, refraction); })
            .describe("How strongly light is bent and mirrored. 1 = not at all, like air, 1.33 = water, 1.5 = glass, 2.4 = diamond.\nYou see the bending only when \"Thickness\" is more than 0.")
            .showIf(isTranslucent);

        surface.addNumber("Thickness", {.min = 0.0f, .max = engine::assets::k_largestThickness, .speed = 0.001f, .decimals = 3, .suffix = " m", .growing = true},
            [this] { return m_document.getMaterial().thickness; },
            [this](float thickness) { change("Change Thickness", &MaterialFile::thickness, thickness); })
            .describe("How thick the material is, measured straight in from the surface. What is behind looks shifted and bent.\nA solid ball: its whole width. A drinking glass: its wall, about 0.003. Water: how deep it is. 0 = a thin film that bends nothing.")
            .showIf(isTranslucent);

        surface.addCheckbox("Two-sided",
            [this] { return m_document.getMaterial().doubleSided; },
            [this](bool isTwoSided) { change("Change Two-sided", &MaterialFile::doubleSided, isTwoSided); })
            .describe("Shows the surface from behind too, for example for leaves, curtains and paper")
            .showIf(isMesh);

        addColor(surface, "Base color")
            .describe("The color of the surface. A line into \"Base color\" replaces it.")
            .showIf([this] { return isCustom() && !isJoined(SurfaceInput::BaseColor); });

        addTexturedShare(surface, "Roughness", &MaterialFile::roughness, MaterialNode::RoughnessTexture, SurfaceInput::Roughness, "How rough the surface is. 0 = a mirror, 1 = completely matt.");
        addTexturedShare(surface, "Metallic", &MaterialFile::metallic, MaterialNode::MetallicTexture, SurfaceInput::Metallic, "Whether the surface is metal. 0 = no metal, 1 = metal.");

        addShare(surface, "Occlusion", &MaterialFile::occlusion, k_timesTexture)
            .describe("How much of the dark corners in the texture is used. 0 = none.")
            .showIf([this] { return hasSource(MaterialNode::OcclusionTexture); });

        surface.addVector("Repeat", {.min = engine::assets::k_smallestRepeat, .max = engine::assets::k_largestRepeat, .speed = 0.02f},
            [this] { return m_document.getMaterial().repeat; },
            [this](math::Vec2 repeat) { change("Change Repeat", &MaterialFile::repeat, repeat); })
            .describe("How many times the textures are shown where they were shown once, sideways and up and down.\n4 and 4 shows them 16 times, each one much smaller. It counts for all textures of this material.\nA texture only repeats when its \"Tiling\" allows it, you find that in the texture window.")
            .showIf([this] { return hasTexture(); });

        PropertyList& glow = addSection("Glow");

        const auto isGlowUsed = [this] { return isSurfaceInputUsed(m_document.getMaterial(), SurfaceInput::Glow); };
        const auto hasGlowNumbers = [this, isGlowUsed] { return isGlowUsed() && !isJoined(SurfaceInput::Glow); };

        glow.addText([isGlowUsed] { return std::string(isGlowUsed() ? "Comes from the line into \"Glow\"" : "Switch on \"Change glow\" above"); })
            .showIf([hasGlowNumbers] { return !hasGlowNumbers(); });

        glow.addColor("Glow color",
            [this] { return m_document.getGlow().color; },
            [this](math::Vec3 color)
            {
                const float strength = m_document.getGlow().strength;
                m_document.setGlow({color, strength > 0.0f ? strength : 1.0f});
            })
            .describe("The color of the light that the surface sends out")
            .showIf(hasGlowNumbers);

        glow.addNumber("Glow strength", {.min = 0.0f, .max = MaterialDocument::Glow::k_strongest, .speed = 0.01f, .growing = true},
            [this] { return m_document.getGlow().strength; },
            [this](float strength) { m_document.setGlow({m_document.getGlow().color, strength}); })
            .describe("How bright the surface glows. 0 = off.")
            .showIf(hasGlowNumbers);

        PropertyList& plants = addSection("Leaves and cloth");

        plants.addText([] { return std::string("Not for decals"); })
            .showIf(isDecal);

        addShare(plants, "Subsurface", &MaterialFile::subsurface)
            .describe("Light from behind shines through, for example in leaves, curtains and paper. 0 is off, a leaf is about 0.5.")
            .showIf([this, isMesh] { return isMesh() && !isJoined(SurfaceInput::Subsurface); });

        plants.addColor("Subsurface color", [this] { return m_document.getMaterial().subsurfaceColor; }, [this](math::Vec3 color) { change("Change Subsurface Color", &MaterialFile::subsurfaceColor, color); })
            .describe("The color that the light gets on its way through")
            .enableIf([this] { return m_document.getMaterial().subsurface > 0.0f || isJoined(SurfaceInput::Subsurface); })
            .showIf(isMesh);

        addShare(plants, "Flutter", &MaterialFile::flutter)
            .describe("How much the surface trembles in the wind, for leaves and grass. 0 is off, leaves are about 0.5.\nYou see it in the scene, not on the ball. The scene needs a Wind component.")
            .showIf(isMesh);
    }

    void MaterialValues::showColor()
    {
        addColor(addSection("Color"), "Color").describe("White changes nothing");
    }

    void MaterialValues::showTexture(MaterialNode node)
    {
        m_texture = &m_content->add<ui::Section>("Texture").getContent().add<TextureField>(m_database, m_pictures, m_assetPictures, k_nameWidth);
        m_texture->getTexture = [this, node] { return MaterialGraph::findTexture(m_document.getMaterial(), node); };
        m_texture->onPicked = [this, node](const std::filesystem::path& file) { m_document.setTexture(node, m_database.makeTextureReference(file)); };
    }

    void MaterialValues::showMultiply()
    {
        auto& result = addSection("Multiply").addRow("Result").getContent().add<ui::Label>("A \xC3\x97 B");
        result.setTooltip("Colors the texture. White changes nothing, darker colors make the texture darker.");
    }

    bool MaterialValues::hasSource(MaterialNode ownTexture) const
    {
        return !isCustom() && MaterialGraph::findSource(m_document.getMaterial(), ownTexture).has_value();
    }

    bool MaterialValues::hasTexture() const
    {
        const MaterialFile& material = m_document.getMaterial();

        if(material.shader && std::ranges::any_of(material.shader->getNodes(), [](const ShaderNode& node) { return node.type == ShaderNodeType::Texture; }))
            return true;

        return std::ranges::any_of(k_textureNodes, [&material](MaterialNode node) { return MaterialGraph::findTexture(material, node).has_value(); });
    }

    bool MaterialValues::isCustom() const
    {
        return m_document.getMaterial().shader.has_value();
    }

    bool MaterialValues::isJoined(SurfaceInput input) const
    {
        return isCustom() && m_document.getMaterial().shader->isJoined(input);
    }

    PropertyList& MaterialValues::addSection(std::string title)
    {
        m_lists.push_back(&m_content->add<ui::Section>(std::move(title)).getContent().add<PropertyList>(k_nameWidth));
        return *m_lists.back();
    }

    PropertyRow& MaterialValues::addColor(PropertyList& list, std::string name)
    {
        const std::string label = "Change " + name;

        return list.addColor(std::move(name),
            [this] { return math::Vec3(m_document.getMaterial().color); },
            [this, label](math::Vec3 color) { change(label, &MaterialFile::color, math::Vec4(color, m_document.getMaterial().color.a)); });
    }

    PropertyRow& MaterialValues::addShare(PropertyList& list, std::string name, Member<float> member, std::string suffix)
    {
        const std::string label = "Change " + name;

        return list.addNumber(std::move(name), {.min = 0.0f, .max = 1.0f, .speed = 0.005f, .suffix = std::move(suffix)},
            [this, member] { return m_document.getMaterial().*member; },
            [this, member, label](float share) { change(label, member, share); });
    }

    PropertyRow& MaterialValues::addDecalChange(PropertyList& list, std::string name, bool DecalChanges::* part)
    {
        return list.addCheckbox(std::move(name),
            [this, part] { return m_document.getMaterial().decalChanges.*part; },
            [this, part](bool isChanged)
            {
                DecalChanges changes = m_document.getMaterial().decalChanges;
                changes.*part = isChanged;
                change("Change Decal", &MaterialFile::decalChanges, changes);
            });
    }

    void MaterialValues::addTexturedShare(PropertyList& list, std::string name, Member<float> member, MaterialNode ownTexture, SurfaceInput input, const std::string& text)
    {
        addShare(list, name, member)
            .describe(text)
            .showIf([this, ownTexture, input] { return !hasSource(ownTexture) && !isJoined(input); });

        addShare(list, name, member, k_timesTexture)
            .describe(text + "\nThe texture decides, this number is multiplied with it. 1 = exactly like the texture.")
            .showIf([this, ownTexture] { return hasSource(ownTexture); });
    }

    template<typename T>
    void MaterialValues::change(std::string_view label, Member<T> member, const T& value)
    {
        MaterialFile material = m_document.getMaterial();
        material.*member = value;
        m_document.change(label, material);
    }
} //namespace vlx::editor
