#include "shader/child_values.hpp"

#include "engine/assets/material_file.hpp"

#include "vellumix/core/path.hpp"
#include "vellumix/math/math.hpp"
#include "vellumix/ui/scroll_area.hpp"

#include <algorithm>
#include <filesystem>
#include <format>
#include <optional>
#include <utility>

namespace vlx::editor
{
    using engine::assets::AssetReference;
    using engine::assets::NumberRange;
    using engine::assets::ShaderGraph;
    using engine::assets::ShaderNode;
    using engine::assets::ShaderNodeType;

    ChildValues::ChildValues(MaterialDocument& document, engine::assets::AssetDatabase& database, const TexturePictures& pictures, AssetPictures& assetPictures) : m_document(document), m_database(database), m_pictures(pictures), m_assetPictures(assetPictures)
    {
        constexpr float k_gap = 10.0f;
        constexpr float k_textGap = 4.0f;
        constexpr math::Vec2 k_padding(16.0f);

        setLayout({ui::Direction::Column});

        auto& scroll = add<ui::ScrollArea>();
        scroll.setStretch(1.0f);
        m_area = &scroll.getContent();
        m_area->setLayout({ui::Direction::Column, k_gap, k_padding, ui::Align::Start});

        auto& text = m_area->add<ui::Widget>();
        text.setLayout({ui::Direction::Column, k_textGap});
        m_hint = &text.add<ui::Label>("");
        m_help = &text.add<ui::Label>("");
        m_help->setStyle(ui::TextStyle::Dim);
    }

    void ChildValues::update()
    {
        std::vector<Box> boxes = findBoxes();

        if(!m_list || boxes != m_boxes)
        {
            m_boxes = std::move(boxes);
            addRows();
        }

        showHint();
        m_list->update();
    }

    void ChildValues::updatePickers()
    {
        for(TexturePicker* picker : m_pickers)
            picker->update();
    }

    bool ChildValues::acceptsFocus() const
    {
        return true;
    }

    bool ChildValues::acceptsTabFocus() const
    {
        return false;
    }

    std::vector<ChildValues::Box> ChildValues::findBoxes() const
    {
        const std::optional<ShaderGraph>& shader = m_document.getMaterial().shader;
        std::vector<Box> boxes;

        if(!shader)
            return boxes;

        for(const ShaderNode& node : shader->getNodes())
        {
            if(!node.name.empty())
                boxes.push_back({node.id, node.name, node.type});
        }

        std::ranges::sort(boxes, {}, &Box::name);
        return boxes;
    }

    ShaderNode ChildValues::getNode(uint32_t box) const
    {
        const std::optional<ShaderGraph>& shader = m_document.getMaterial().shader;
        const ShaderNode* node = shader ? shader->find(box) : nullptr;
        return node ? *node : ShaderNode{};
    }

    NumberLimits ChildValues::findLimits(uint32_t box) const
    {
        const std::optional<ShaderGraph>& shader = m_document.getMaterial().shader;
        const NumberRange range = shader ? shader->findRange({box}) : NumberRange{};
        return {range.min, range.max};
    }

    void ChildValues::addRows()
    {
        constexpr float k_nameWidth = 150.0f;
        constexpr float k_listWidth = 460.0f;

        if(m_list)
            m_list->deleteLater();

        m_pickers.clear();
        m_list = &m_area->add<PropertyList>(k_nameWidth);
        m_list->setSize({k_listWidth, 0.0f});

        for(const Box& box : m_boxes)
        {
            addRow(box)
                .shortenName()
                .canReset("Back to the value of the parent", [this, id = box.id] { return m_document.isChanged(id); }, [this, id = box.id] { m_document.resetValue(id); });
        }
    }

    PropertyRow& ChildValues::addRow(const Box& box)
    {
        const uint32_t id = box.id;

        switch(box.type)
        {
            case ShaderNodeType::Texture:
                return addTexture(box);

            case ShaderNodeType::Color:
                return m_list->addColor(box.name,
                    [this, id] { return getNode(id).color; },
                    [this, id](math::Vec3 color) { m_document.changeValue(id, color); });

            default:
                return m_list->addNumber(box.name, {.speed = 0.005f, .findLimits = [this, id] { return findLimits(id); }},
                    [this, id] { return getNode(id).number; },
                    [this, id](float number) { m_document.changeValue(id, number); });
        }
    }

    PropertyRow& ChildValues::addTexture(const Box& box)
    {
        constexpr float k_pictureSize = 64.0f;
        constexpr float k_buttonHeight = 28.0f;
        constexpr float k_gap = 4.0f;

        PropertyRow& row = m_list->addRow(box.name);
        row.setSize({0.0f, k_pictureSize});

        ui::Widget& content = row.getContent();
        content.setLayout({ui::Direction::Row, k_gap, {}, ui::Align::Center});

        auto& picture = content.add<ui::Image>();
        picture.setSize(math::Vec2(k_pictureSize));

        auto& choice = content.add<ui::Button>("");
        choice.setSize({0.0f, k_buttonHeight});
        choice.setStretch(1.0f);
        choice.setElide(ui::Elide::Middle);

        auto& picker = choice.add<TexturePicker>(m_database, m_assetPictures);
        m_pickers.push_back(&picker);
        picker.onPicked = [this, id = box.id](const std::filesystem::path& file) { m_document.changeValue(id, m_database.makeTextureReference(file)); };

        choice.onClicked = [this, id = box.id, &picker]
        {
            const std::optional<AssetReference> texture = getNode(id).texture;
            picker.setFile(texture ? m_database.findPath(*texture) : std::nullopt);
            picker.openBelow();
        };

        row.onUpdate = [this, id = box.id, &picture, &choice] { showTexture(id, picture, choice); };
        return row;
    }

    void ChildValues::showTexture(uint32_t box, ui::Image& picture, ui::Button& choice) const
    {
        const std::optional<AssetReference> texture = getNode(box).texture;

        if(!texture)
        {
            picture.setBitmap(nullptr);
            choice.setText("No texture");
            choice.setTooltip("Click to choose a texture");
            return;
        }

        const TexturePictures::Picture* pictures = m_pictures.find(*texture);
        const std::optional<std::filesystem::path> file = m_database.findPath(*texture);
        const std::filesystem::path shown = file.value_or(core::fromUtf8(texture->lastPath));

        picture.setBitmap(pictures ? pictures->large : nullptr);
        choice.setText((file ? "" : "Missing: ") + core::toUtf8(shown.filename()));
        choice.setTooltip(m_pictures.describe(*texture) + "\nClick to use another texture");
    }

    void ChildValues::showHint()
    {
        const engine::assets::MaterialFile& material = m_document.getMaterial();
        const std::filesystem::path parent = m_database.getMaterialPath(m_document.getPath()).parent;
        const std::string name = core::toUtf8(parent.stem());

        if(parent.empty() && material.parent)
        {
            m_hint->setStyle(ui::TextStyle::Warning);
            m_hint->setText(std::format("The parent material can not be used: {}", material.parent->file.lastPath));
            m_help->setText("It is missing or a child itself. This material looks plain until it is back, your changed values stay in its file.");
            return;
        }

        m_hint->setStyle(ui::TextStyle::Normal);

        if(!m_boxes.empty())
        {
            m_hint->setText(std::format("Child of {}", name));
            m_help->setText("A value that you change here stays. All others follow the parent.");
            return;
        }

        m_hint->setText(std::format("{} has no boxes with a name yet", name));
        m_help->setText(material.shader ? "Open the parent and give a name to a box (F2). Then you can change its value here." : "Open the parent, turn it into a custom shader and give a name to a box (F2). Then you can change its value here.");
    }
} //namespace vlx::editor
