#include "shader/shader_values.hpp"

#include "shader/texture_content.hpp"

#include "engine/assets/material_file.hpp"

#include "vellumix/math/math.hpp"
#include "vellumix/ui/scroll_area.hpp"
#include "vellumix/ui/section.hpp"

#include <cstddef>
#include <filesystem>
#include <utility>

namespace vlx::editor
{
    using engine::assets::MaterialFile;
    using engine::assets::NumberRange;
    using engine::assets::ShaderGraph;
    using engine::assets::ShaderNode;
    using engine::assets::ShaderNodeKind;
    using engine::assets::ShaderNodeType;
    using engine::assets::ShaderPin;
    using engine::assets::TextureContent;

    static constexpr float k_nameWidth = 116.0f;

    ShaderValues::ShaderValues(MaterialDocument& document, engine::assets::AssetDatabase& database, const TexturePictures& pictures, AssetPictures& assetPictures) : m_document(document), m_database(database), m_pictures(pictures), m_assetPictures(assetPictures)
    {
        setLayout({ui::Direction::Column});

        auto& scroll = add<ui::ScrollArea>();
        scroll.setStretch(1.0f);
        m_area = &scroll.getContent();
        m_area->setLayout({ui::Direction::Column});
    }

    void ShaderValues::show(uint32_t node)
    {
        if(m_content)
            m_content->deleteLater();

        m_node = node;
        m_list = nullptr;
        m_texture = nullptr;
        m_content = &m_area->add<ui::Widget>();
        m_content->setLayout({ui::Direction::Column});

        switch(getNode().type)
        {
            case ShaderNodeType::Texture: showTexture(); break;
            case ShaderNodeType::Color: showColor(); break;
            case ShaderNodeType::Number: showNumber(); break;
            case ShaderNodeType::Multiply: showInputs("A \xC3\x97 B"); break;
            case ShaderNodeType::Add: showInputs("A + B"); break;
            case ShaderNodeType::Mix: showInputs("Amount 0 = A, 1 = B"); break;
            case ShaderNodeType::Time: showInputs("Wave goes from 0 to 1 and back"); break;
            case ShaderNodeType::MoveTexture: showInputs("1 = one whole texture further"); break;
            case ShaderNodeType::Noise: showInputs("Bigger number = bigger spots"); break;
            case ShaderNodeType::EdgeGlow: showInputs("Bigger number = thinner edge"); break;
            case ShaderNodeType::Surface: break;
        }

        update();
    }

    void ShaderValues::update()
    {
        if(m_list)
            m_list->update();

        if(m_texture)
            m_texture->update();
    }

    void ShaderValues::updatePicker()
    {
        if(m_texture)
            m_texture->updatePicker();
    }

    void ShaderValues::showTexture()
    {
        ui::Widget& section = m_content->add<ui::Section>("Texture").getContent();
        m_list = &section.add<PropertyList>(k_nameWidth);
        addName();

        m_texture = &section.add<TextureField>(m_database, m_pictures, m_assetPictures, k_nameWidth);
        m_texture->getTexture = [this] { return getNode().texture; };

        m_texture->onPicked = [this](const std::filesystem::path& file)
        {
            change("Change Texture", [&](ShaderNode& node)
            {
                node.texture = m_database.makeTextureReference(file);
                node.content = guessTextureContent(file);
            });
        };

        m_texture->getProperties().addOptions("Holds", {"Color", "Normal", "Numbers"},
            [this] { return static_cast<size_t>(getNode().content); },
            [this](size_t index) { change("Change Texture", [index](ShaderNode& node) { node.content = static_cast<TextureContent>(index); }); })
            .describe("What is inside the texture. Vellumix guesses it, change it here when the guess is wrong.\nColor: what you see, for example wood or a glow. Normal: small bumps, looks blue and purple.\nNumbers: roughness, metallic, occlusion or a mask.");
    }

    void ShaderValues::showColor()
    {
        PropertyList& list = addList("Color");
        addName();

        list.addColor("Color",
            [this] { return getNode().color; },
            [this](math::Vec3 color) { change("Change Color", [&color](ShaderNode& node) { node.color = color; }); });
    }

    void ShaderValues::showNumber()
    {
        const auto findLimits = [this]
        {
            const std::optional<ShaderGraph>& shader = m_document.getMaterial().shader;
            const NumberRange range = shader ? shader->findRange({m_node}) : NumberRange{};
            return NumberLimits{range.min, range.max};
        };

        PropertyList& list = addList("Number");
        addName();

        list.addNumber("Number", {.speed = 0.005f, .findLimits = findLimits},
            [this] { return getNode().number; },
            [this](float number) { change("Change Number", [number](ShaderNode& node) { node.number = number; }); });
    }

    void ShaderValues::showInputs(std::string_view text)
    {
        const ShaderNodeKind& kind = ShaderNodeKind::get(getNode().type);
        PropertyList& list = addList(std::string(kind.name));
        list.addText([text = std::string(text)] { return text; });

        for(uint32_t pin = 0; pin < kind.inputs.size(); ++pin)
        {
            const ShaderPin& input = kind.inputs[pin];

            if(!input.hasNumber())
                continue;

            const NumberRange range = input.getRange();

            list.addNumber(std::string(input.name), {.min = range.min, .max = range.max, .speed = input.dragSpeed},
                [this, pin] { return getInputNumber(pin); },
                [this, pin](float number) { change("Change Number", [&](ShaderNode& node) { node.setInputNumber(pin, number); }); })
                .describe("Counts while no line goes into this input")
                .showIf([this, pin] { return !isJoined(pin); });
        }
    }

    PropertyList& ShaderValues::addList(std::string title)
    {
        m_list = &m_content->add<ui::Section>(std::move(title)).getContent().add<PropertyList>(k_nameWidth);
        return *m_list;
    }

    void ShaderValues::addName()
    {
        const auto rename = [this](const std::string& name)
        {
            MaterialFile material = m_document.getMaterial();

            if(!material.shader)
                return;

            material.shader->setName(m_node, name);
            m_document.change("Rename Box", material);
        };

        m_list->addTextField("Name", "No name", [this] { return getNode().name; }, rename)
            .describe("Your own name for this box, for example Fire color. The box shows it as its title.");
    }

    ShaderNode ShaderValues::getNode() const
    {
        const std::optional<ShaderGraph>& shader = m_document.getMaterial().shader;
        const ShaderNode* node = shader ? shader->find(m_node) : nullptr;
        return node ? *node : ShaderNode{};
    }

    float ShaderValues::getInputNumber(uint32_t pin) const
    {
        const ShaderNode node = getNode();
        return pin < ShaderNodeKind::get(node.type).inputs.size() ? node.getInputNumber(pin) : 0.0f;
    }

    bool ShaderValues::isJoined(uint32_t pin) const
    {
        const std::optional<ShaderGraph>& shader = m_document.getMaterial().shader;
        return shader && shader->findSource({m_node, pin}).has_value();
    }

    void ShaderValues::change(std::string_view label, const std::function<void(ShaderNode&)>& edit)
    {
        MaterialFile material = m_document.getMaterial();
        ShaderNode* node = material.shader ? material.shader->find(m_node) : nullptr;

        if(!node)
            return;

        edit(*node);
        m_document.change(label, material);
    }
} //namespace vlx::editor
