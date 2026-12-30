#include "texture_window.hpp"

#include "format_bytes.hpp"

#include "engine/upload.hpp"

#include "vellumix/core/path.hpp"
#include "vellumix/ui/combo_box.hpp"
#include "vellumix/ui/separator.hpp"

#include <algorithm>
#include <format>
#include <optional>
#include <utility>
#include <vector>

namespace vlx::editor
{
    using engine::assets::TextureData;
    using engine::assets::TextureKind;

    static constexpr float k_gap = 6.0f;

    TextureWindow::TextureWindow(const TextureWindowDesc& desc) : m_device(desc.device), m_database(desc.database), m_models(desc.models), m_document(desc.database, desc.threadPool, [&models = desc.models](const std::filesystem::path& texture) { return models.findTextureImport(texture); })
    {
        constexpr float k_padding = 8.0f;
        constexpr float k_columnGap = 12.0f;

        setLayout({ui::Direction::Column, k_gap, math::Vec2(k_padding)});

        m_path = &add<ui::Label>("");
        m_path->setStyle(ui::TextStyle::Dim);
        m_path->setElide(ui::Elide::Start);

        auto& columns = add<ui::Widget>();
        columns.setLayout({ui::Direction::Row, k_columnGap});
        columns.setStretch(1.0f);
        addPicture(columns);
        addProperties(columns);

        m_document.onChanged = [this](const std::filesystem::path& texture)
        {
            m_models.reloadTexture(texture);

            if(onTextureChanged)
                onTextureChanged();
        };
    }

    void TextureWindow::open(const std::filesystem::path& texture)
    {
        const std::string path = core::toUtf8(texture.lexically_relative(m_database.getRoot()).generic_u8string());
        m_path->setText(path);
        m_path->setTooltip(path);

        m_document.open(texture);
        m_loadedTexture = m_models.findTexture(texture);
        m_picture->clear();
        m_texture.reset();
        showLook({});
    }

    void TextureWindow::focusPicture()
    {
        m_picture->requestFocus();
    }

    void TextureWindow::showAll()
    {
        m_picture->showAll();
    }

    void TextureWindow::update()
    {
        const bool modelsAreLoading = m_models.isLoading();

        if(std::exchange(m_modelsWereLoading, modelsAreLoading) && !modelsAreLoading)
        {
            m_document.refresh();
            m_loadedTexture = m_models.findTexture(m_document.getPath());
        }

        if(m_document.update())
            showTexture();

        ui::TextureLook look = m_picture->getLook();
        look.tiling = m_document.getTiling();
        m_picture->setLook(look);

        showToolbar();
        m_properties->update();
    }

    TextureDocument& TextureWindow::getDocument()
    {
        return m_document;
    }

    const TextureDocument& TextureWindow::getDocument() const
    {
        return m_document;
    }

    void TextureWindow::addToolbar(ui::Widget& parent)
    {
        constexpr float k_groupGap = 12.0f;
        constexpr float k_sliderWidth = 140.0f;
        constexpr float k_levelTextWidth = 150.0f;
        constexpr float k_zoomWidth = 64.0f;

        auto& bar = parent.add<ui::Widget>();
        bar.setLayout({ui::Direction::Row, k_groupGap, {}, ui::Align::Center});

        auto& channels = bar.add<ui::Widget>();
        channels.setLayout({ui::Direction::Row, k_gap, {}, ui::Align::Center});

        const auto addChannel = [&](ui::TextureChannel channel, std::string name, std::string tooltip)
        {
            auto& button = channels.add<ui::Button>(std::move(name));
            button.setTooltip(std::move(tooltip));
            button.onClicked = [this, channel]
            {
                ui::TextureLook look = m_picture->getLook();
                look.channel = channel;
                showLook(look);
            };

            m_channels[static_cast<size_t>(channel)] = &button;
        };

        addChannel(ui::TextureChannel::All, "All", "Shows the colors, without the transparency");
        addChannel(ui::TextureChannel::Red, "R", "Shows only the red part.\nIn a packed texture this is often the occlusion.");
        addChannel(ui::TextureChannel::Green, "G", "Shows only the green part.\nIn a packed texture this is often the roughness.");
        addChannel(ui::TextureChannel::Blue, "B", "Shows only the blue part.\nIn a packed texture this is often the metallic part.");
        addChannel(ui::TextureChannel::Alpha, "A", "Shows the transparency. White = solid, black = see-through.");

        m_copies = &bar.add<ui::Button>("3 x 3");
        m_copies->setTooltip("Shows the texture nine times side by side.\nSo you see whether its edges fit together and what \"Tiling\" does.");
        m_copies->onClicked = [this]
        {
            constexpr uint32_t k_copies = 3;

            ui::TextureLook look = m_picture->getLook();
            look.copies = look.copies == 1 ? k_copies : 1;
            showLook(look);
        };

        m_levels = &bar.add<ui::Widget>();
        m_levels->setLayout({ui::Direction::Row, k_gap, {}, ui::Align::Center});
        m_levels->setTooltip("Mipmaps are smaller copies of the texture. The graphics card takes a small one when the object is far away.\n0 is the biggest one.");
        m_levels->add<ui::Label>("Mipmap").setStyle(ui::TextStyle::Dim);

        m_level = &m_levels->add<ui::Slider>();
        m_level->setStep(1.0f);
        m_level->setSize({k_sliderWidth, 0.0f});
        m_level->onChanged = [this](float level)
        {
            ui::TextureLook look = m_picture->getLook();
            look.level = static_cast<uint32_t>(level);
            showLook(look);
        };

        m_levelText = &m_levels->add<ui::Label>("");
        m_levelText->setSize({k_levelTextWidth, 0.0f});

        m_state = &bar.add<ui::Label>("");
        m_state->setElide(ui::Elide::End);
        m_state->setStretch(1.0f);

        m_zoom = &bar.add<ui::Button>("100%");
        m_zoom->setSize({k_zoomWidth, 0.0f});
        m_zoom->setTooltip("Shows the whole texture again (Home).\nThe mouse wheel zooms, dragging moves the picture. 100% = one pixel of the texture is one pixel of the screen.");
        m_zoom->onClicked = [this] { m_picture->showAll(); };
    }

    void TextureWindow::addPicture(ui::Widget& parent)
    {
        auto& column = parent.add<ui::Widget>();
        column.setLayout({ui::Direction::Column, k_gap});
        column.setStretch(1.0f);
        addToolbar(column);

        m_picture = &column.add<ui::TextureView>();
        m_picture->setStretch(1.0f);
    }

    void TextureWindow::addProperties(ui::Widget& parent)
    {
        constexpr float k_width = 340.0f;
        constexpr float k_nameWidth = 112.0f;

        m_properties = &parent.add<PropertyList>(k_nameWidth);
        m_properties->setSize({k_width, 0.0f});

        addInfo("Size", [this] { return getSizeText(); }).describe("How big the texture is in the scene, in pixels");
        addInfo("Loaded now", [this] { return getLoadedText(); }).describe("The biggest mipmap that is in video memory right now. With Texture streaming on it depends on how close the camera is.");
        addInfo("Mipmaps", [this] { return std::to_string(m_document.getInfo().levels); }).describe("How many sizes of this texture there are, the biggest one included");
        addInfo("Format", [this] { return getFormatText(); }).describe("How the graphics card stores the texture");
        addInfo("Video memory", [this] { return formatBytes(m_document.getInfo().memoryBytes); }).describe("What the texture needs on the graphics card with all mipmaps");
        addInfo("File", [this] { return formatBytes(m_document.getInfo().fileBytes); }).describe("The size of the file in the project");
        addInfo("Used as", [this] { return getUseText(); }).describe("What the materials in the scene use this texture for.\nNormal = bumps. Surface values = occlusion, roughness and metallic.");

        m_properties->add<ui::Separator>();
        addSettings();
    }

    PropertyRow& TextureWindow::addInfo(std::string name, std::function<std::string()> getText)
    {
        PropertyRow& row = m_properties->addRow(std::move(name));

        auto& label = row.getContent().add<ui::Label>("");
        label.setElide(ui::Elide::End);
        label.setStretch(1.0f);

        row.onUpdate = [this, &label, getText = std::move(getText)] { label.setText(m_document.getInfo().levels > 0 ? getText() : "-"); };
        return row;
    }

    PropertyRow& TextureWindow::addChoice(std::string name, std::function<std::vector<std::string>()> getItems, std::function<size_t()> getSelected, std::function<void(size_t)> select)
    {
        PropertyRow& row = m_properties->addRow(std::move(name));

        auto& box = row.getContent().add<ui::ComboBox>();
        box.setStretch(1.0f);
        box.onSelected = std::move(select);

        row.onUpdate = [&box, getItems = std::move(getItems), getSelected = std::move(getSelected), shown = std::vector<std::string>()]() mutable
        {
            std::vector<std::string> items = getItems();

            if(items != shown)
            {
                shown = items;
                box.setItems(std::move(items));
            }

            box.setSelected(getSelected());
        };

        return row;
    }

    void TextureWindow::addSettings()
    {
        const auto describe = [this](const std::string& name, uint64_t memoryBytes)
        {
            return m_document.getInfo().levels > 0 ? std::format("{} ({})", name, formatBytes(memoryBytes)) : name;
        };

        const auto getCompressions = [this, describe]
        {
            return std::vector{describe("Compressed", m_document.getMemoryBytes(true)), describe("Uncompressed", m_document.getMemoryBytes(false))};
        };

        addChoice("Compression", getCompressions, [this] { return m_document.isCompressed() ? size_t{0} : size_t{1}; }, [this](size_t index) { m_document.setCompressed(index == 0); })
            .describe("Compressed needs a quarter of the video memory and loses a little quality.\nUncompressed keeps every pixel as it is in the file.\nThe file itself is never changed.")
            .showIf([this] { return m_document.canCompress(); });

        addInfo("Compression", [] { return std::string("As in the file"); })
            .describe("A DDS file is already made for the graphics card, so Vellumix uses it as it is")
            .showIf([this] { return !m_document.canCompress(); });

        const auto getSizes = [this, describe]
        {
            std::vector<std::string> items;

            for(const TextureSize& size : m_document.getSizes())
                items.push_back(describe(items.empty() ? "Full size" : std::to_string(size.side), size.memoryBytes));

            return items;
        };

        addChoice("Maximum size", getSizes, [this] { return m_document.getChosenSize(); }, [this](size_t index) { m_document.chooseSize(index); })
            .describe("Vellumix never uses this texture bigger than this. The number is the longer side in pixels.\nEvery step down needs only a quarter of the video memory, but close up the texture looks more blurry.\nThe file itself is never changed, so you can always go back to the full size.")
            .showIf([this] { return m_document.canChooseSize(); });

        m_properties->addCheckbox("Always full size", [this] { return m_document.isAlwaysFullSize(); }, [this](bool alwaysFullSize) { m_document.setAlwaysFullSize(alwaysFullSize); })
            .describe("Keeps the whole texture in video memory, also when the camera is far away or memory is full.\nNormally Vellumix loads only the mipmaps you can see (setting \"Texture streaming\").\nTurn it on for a texture that must be sharp at once, for example a sign right after the camera jumps.\nIt never gets bigger than \"Maximum size\".\nAre occlusion, roughness and metallic separate files? Then one of them is enough.")
            .showIf([this] { return m_document.canChooseSize(); });

        m_properties->addOptions("Tiling", {"Repeat", "Only sideways", "Only up and down", "Off"},
            [this] { return static_cast<size_t>(m_document.getTiling()); },
            [this](size_t index) { m_document.setTiling(static_cast<gpu::TextureTiling>(index)); })
            .describe("What happens at the edges when a surface is bigger than the texture. Click \"3 x 3\" to see it.\nRepeat: the texture starts again. For walls and floors.\nOnly sideways: it stops at the top and bottom. For fences and strips of grass.\nOnly up and down: it stops at the left and right. For ropes and pillars.\nOff: it stops at every edge. For signs, stickers and single leaves.\nWhere it stops, the last row of pixels is stretched outwards.\nAre occlusion, roughness and metallic separate files? Then set it on all of them.");

        m_properties->addCheckbox("Flip green", [this] { return m_document.isGreenFlipped(); }, [this](bool flipped) { m_document.setGreenFlipped(flipped); })
            .describe("Turn this on when the bumps look pushed in instead of out.\nThere are two kinds of normal textures, OpenGL and DirectX, and their green part is the other way round.\nThe file itself is never changed.")
            .showIf([this] { return m_document.canFlipGreen(); });
    }

    void TextureWindow::showTexture()
    {
        const std::optional<TextureData> data = m_document.takeData();
        std::unique_ptr<gpu::Texture> texture = data ? engine::uploadTexture(m_device, *data, true) : nullptr;

        if(!texture)
        {
            m_picture->clear();
            m_texture.reset();
            return;
        }

        const TextureInfo& info = m_document.getInfo();

        ui::TextureLook look = m_picture->getLook();
        look.level = std::min(look.level, info.levels - 1);
        look.isNormal = info.format == gpu::Format::BC5Unorm;

        m_level->setRange(0.0f, static_cast<float>(info.levels - 1));
        m_picture->setTexture(texture->getIndex(), math::Vec2(info.width, info.height));
        m_texture = std::move(texture);
        showLook(look);
    }

    void TextureWindow::showLook(const ui::TextureLook& look)
    {
        const TextureInfo& info = m_document.getInfo();

        m_picture->setLook(look);
        m_level->setValue(static_cast<float>(look.level));
        m_levelText->setText(std::format("{}: {} x {}", look.level, std::max(1u, info.width >> look.level), std::max(1u, info.height >> look.level)));

        for(size_t channel = 0; channel < m_channels.size(); ++channel)
            m_channels[channel]->setStyle(channel == static_cast<size_t>(look.channel) ? ui::ButtonStyle::Accent : ui::ButtonStyle::Normal);

        m_copies->setStyle(look.copies > 1 ? ui::ButtonStyle::Accent : ui::ButtonStyle::Normal);
    }

    void TextureWindow::showToolbar()
    {
        const bool isLoading = m_document.isLoading();

        m_copies->setVisible(m_texture != nullptr);
        m_levels->setVisible(m_texture && m_document.getInfo().levels > 1);
        m_zoom->setVisible(m_texture != nullptr);
        m_zoom->setText(std::format("{:.0f}%", m_picture->getZoom() * 100.0f));

        m_state->setStyle(isLoading ? ui::TextStyle::Dim : ui::TextStyle::Warning);
        m_state->setText(isLoading ? "Loading..." : m_texture ? "" : "This texture could not be read. The log says why.");
    }

    std::string TextureWindow::getSizeText() const
    {
        const TextureInfo& info = m_document.getInfo();
        const std::string size = std::format("{} x {}", info.width, info.height);
        const bool isFullSize = info.width == info.fileWidth && info.height == info.fileHeight;

        return isFullSize ? size : std::format("{} (file: {} x {})", size, info.fileWidth, info.fileHeight);
    }

    std::string TextureWindow::getLoadedText() const
    {
        const TextureInfo& info = m_document.getInfo();
        const uint32_t loadedSide = m_models.getLoadedSide(m_loadedTexture);

        if(loadedSide == 0)
            return "Nothing";

        uint32_t level = 0;

        while(level + 1 < info.levels && std::max(info.width, info.height) >> level > loadedSide)
            ++level;

        return std::format("{} x {} (mipmap {})", std::max(1u, info.width >> level), std::max(1u, info.height >> level), level);
    }

    std::string TextureWindow::getUseText() const
    {
        if(!m_document.isUsed())
            return "Nothing in this scene";

        switch(m_document.getKind().value_or(TextureKind::Color))
        {
            case TextureKind::Normal: return "Normal";
            case TextureKind::Data: return "Surface values";
            case TextureKind::Cutout: return "Color with holes";
            default: return "Color";
        }
    }

    std::string TextureWindow::getFormatText() const
    {
        switch(m_document.getInfo().format)
        {
            case gpu::Format::RGBA8Unorm: return "RGBA8 (uncompressed)";
            case gpu::Format::BC1Unorm:
            case gpu::Format::BC1Srgb: return "BC1 (compressed)";
            case gpu::Format::BC3Unorm:
            case gpu::Format::BC3Srgb: return "BC3 (compressed)";
            case gpu::Format::BC5Unorm: return "BC5 (compressed)";
            case gpu::Format::BC7Unorm:
            case gpu::Format::BC7Srgb: return "BC7 (compressed)";
            default: return "Unknown";
        }
    }
} //namespace vlx::editor
