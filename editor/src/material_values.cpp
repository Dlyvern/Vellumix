#include "material_values.hpp"

#include "texture_picker.hpp"

#include "vellumix/core/path.hpp"
#include "vellumix/ui/button.hpp"
#include "vellumix/ui/canvas.hpp"
#include "vellumix/ui/scroll_area.hpp"

#include <functional>
#include <memory>
#include <utility>

namespace vlx::editor
{
    using engine::assets::AlphaMode;
    using engine::assets::MaterialFile;

    static constexpr const char* k_timesTexture = " \xC3\x97 texture";

    class MaterialValues::Picture : public ui::Widget
    {
    public:
        Picture()
        {
            setSize({0.0f, TexturePictures::k_largeSize});
        }

        void show(std::shared_ptr<const ui::Bitmap> bitmap)
        {
            if(bitmap == m_bitmap)
                return;

            m_bitmap = std::move(bitmap);
            requestRedraw();
        }

        std::function<void()> onClicked;

    protected:
        void onDraw(ui::Canvas& canvas) override
        {
            const ui::Theme& theme = getTheme();
            canvas.drawRect({}, getSize(), theme.background, theme.radius);

            if(m_bitmap)
                canvas.drawBitmapFitted(*m_bitmap, {}, getSize(), theme.radius);
        }

        void onMouseRelease(bool inside) override
        {
            if(inside && onClicked)
                onClicked();
        }

    private:
        std::shared_ptr<const ui::Bitmap> m_bitmap;
    };

    MaterialValues::MaterialValues(MaterialDocument& document, engine::assets::AssetDatabase& database, const TexturePictures& pictures) : m_document(document), m_database(database), m_pictures(pictures)
    {
        setLayout({ui::Direction::Column});

        auto& scroll = add<ui::ScrollArea>();
        scroll.setStretch(1.0f);
        m_area = &scroll.getContent();
        m_area->setLayout({ui::Direction::Column});
    }

    void MaterialValues::reset()
    {
        m_glow = {};
    }

    void MaterialValues::show(MaterialNode node)
    {
        constexpr float k_gap = 8.0f;

        if(m_content)
            m_content->deleteLater();

        m_lists.clear();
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
        splitGlow();

        for(PropertyList* list : m_lists)
            list->update();
    }

    void MaterialValues::showSurface()
    {
        const auto isCutOut = [this] { return m_document.getMaterial().surface == AlphaMode::Mask; };

        PropertyList& surface = addSection("Surface");

        surface.addOptions("Surface", {"Solid", "Cut-out"},
            [this] { return static_cast<size_t>(m_document.getMaterial().surface); },
            [this](size_t index) { change("Change Surface", &MaterialFile::surface, static_cast<AlphaMode>(index)); })
            .describe("Cut-out leaves holes where the color texture is see-through, for example in leaves and fences");

        addShare(surface, "Cut-out below", &MaterialFile::alphaCutoff)
            .describe("Everything in the texture that is more see-through than this becomes a hole")
            .showIf(isCutOut);

        surface.addCheckbox("Two-sided",
            [this] { return m_document.getMaterial().doubleSided; },
            [this](bool isTwoSided) { change("Change Two-sided", &MaterialFile::doubleSided, isTwoSided); })
            .describe("Shows the surface from behind too, for example for leaves, curtains and paper");

        addTexturedShare(surface, "Roughness", &MaterialFile::roughness, MaterialNode::RoughnessTexture, "How rough the surface is. 0 = a mirror, 1 = completely matt.");
        addTexturedShare(surface, "Metallic", &MaterialFile::metallic, MaterialNode::MetallicTexture, "Whether the surface is metal. 0 = no metal, 1 = metal.");

        addShare(surface, "Occlusion", &MaterialFile::occlusion, k_timesTexture)
            .describe("How much of the dark corners in the texture is used. 0 = none.")
            .showIf([this] { return hasSource(MaterialNode::OcclusionTexture); });

        if(m_document.getMaterial().transparent)
            addText(surface, "Transparent", "Yes, drawn solid for now").setTooltip("The model says that this surface is see-through, like glass. Vellumix can not draw that yet.");

        PropertyList& glow = addSection("Glow");

        glow.addColor("Glow color", [this] { return m_glow.color; }, [this](math::Vec3 color) { changeGlow({color, m_glow.strength > 0.0f ? m_glow.strength : 1.0f}); })
            .describe("The color of the light that the surface sends out");

        glow.addNumber("Glow strength", {.min = 0.0f, .max = 1000.0f, .speed = 0.01f, .growing = true}, [this] { return m_glow.strength; }, [this](float strength) { changeGlow({m_glow.color, strength}); })
            .describe("How bright the surface glows. 0 = off.");

        PropertyList& plants = addSection("Leaves and cloth");

        addShare(plants, "Subsurface", &MaterialFile::subsurface)
            .describe("Light from behind shines through, for example in leaves, curtains and paper. 0 is off, a leaf is about 0.5.");

        plants.addColor("Subsurface color", [this] { return m_document.getMaterial().subsurfaceColor; }, [this](math::Vec3 color) { change("Change Subsurface Color", &MaterialFile::subsurfaceColor, color); })
            .describe("The color that the light gets on its way through")
            .enableIf([this] { return m_document.getMaterial().subsurface > 0.0f; });

        addShare(plants, "Flutter", &MaterialFile::flutter)
            .describe("How much the surface trembles in the wind, for leaves and grass. 0 is off, leaves are about 0.5.\nYou see it in the scene, not on the ball. The scene needs a Wind component.");
    }

    void MaterialValues::showColor()
    {
        PropertyList& list = addSection("Color");

        const auto set = [this](math::Vec3 color) { change("Change Color", &MaterialFile::color, math::Vec4(color, m_document.getMaterial().color.a)); };
        list.addColor("Color", [this] { return math::Vec3(m_document.getMaterial().color); }, set).describe("White changes nothing");
    }

    void MaterialValues::showTexture(MaterialNode node)
    {
        auto& section = m_content->add<ui::Section>("Texture");
        auto& picture = section.getContent().add<Picture>();
        auto& choice = section.getContent().add<ui::Button>("");
        choice.setElide(ui::Elide::Middle);

        auto& picker = choice.add<TexturePicker>(m_database);
        picker.onPicked = [this, node](const std::filesystem::path& file) { m_document.setTexture(node, m_database.makeTextureReference(file)); };

        choice.onClicked = [this, node, &picker]
        {
            picker.setFile(findFile(node));
            picker.openBelow();
        };

        picture.onClicked = choice.onClicked;

        PropertyList& list = addList(section);
        PropertyRow& row = list.addRow("Size");
        auto& size = row.getContent().add<ui::Label>("");
        ui::Label& folder = addText(list, "Folder", "");
        folder.setElide(ui::Elide::Start);

        row.onUpdate = [this, node, &picture, &choice, &size, &folder]
        {
            const std::optional<engine::assets::AssetReference> texture = MaterialGraph::findTexture(m_document.getMaterial(), node);

            if(!texture)
                return;

            const std::optional<std::filesystem::path> file = findFile(node);
            const std::filesystem::path shown = file ? file->lexically_relative(m_database.getRoot()) : core::fromUtf8(texture->lastPath);
            const TexturePictures::Picture* pictures = m_pictures.find(*texture);
            const std::string tooltip = m_pictures.describe(*texture) + "\nClick to use another texture";

            picture.show(pictures ? pictures->large : nullptr);
            picture.setTooltip(tooltip);
            choice.setText((file ? "" : "Missing: ") + core::toUtf8(shown.filename()));
            choice.setTooltip(tooltip);
            size.setText(m_pictures.getSizeText(*texture));
            folder.setText(core::toUtf8(shown.parent_path().generic_u8string()));
            folder.setTooltip(folder.getText());
        };
    }

    void MaterialValues::showMultiply()
    {
        PropertyList& list = addSection("Multiply");
        addText(list, "Result", "A \xC3\x97 B").setTooltip("Colors the texture. White changes nothing, darker colors make the texture darker.");
    }

    std::optional<std::filesystem::path> MaterialValues::findFile(MaterialNode node) const
    {
        const std::optional<engine::assets::AssetReference> texture = MaterialGraph::findTexture(m_document.getMaterial(), node);
        return texture ? m_database.findPath(*texture) : std::nullopt;
    }

    bool MaterialValues::hasSource(MaterialNode ownTexture) const
    {
        return MaterialGraph::findSource(m_document.getMaterial(), ownTexture).has_value();
    }

    PropertyList& MaterialValues::addSection(std::string title)
    {
        return addList(m_content->add<ui::Section>(std::move(title)));
    }

    PropertyList& MaterialValues::addList(ui::Section& section)
    {
        constexpr float k_nameWidth = 116.0f;

        m_lists.push_back(&section.getContent().add<PropertyList>(k_nameWidth));
        return *m_lists.back();
    }

    PropertyRow& MaterialValues::addShare(PropertyList& list, std::string name, Member<float> member, std::string suffix)
    {
        const std::string label = "Change " + name;

        return list.addNumber(std::move(name), {.min = 0.0f, .max = 1.0f, .speed = 0.005f, .suffix = std::move(suffix)},
            [this, member] { return m_document.getMaterial().*member; },
            [this, member, label](float share) { change(label, member, share); });
    }

    void MaterialValues::addTexturedShare(PropertyList& list, std::string name, Member<float> member, MaterialNode ownTexture, const std::string& text)
    {
        addShare(list, name, member)
            .describe(text)
            .showIf([this, ownTexture] { return !hasSource(ownTexture); });

        addShare(list, name, member, k_timesTexture)
            .describe(text + "\nThe texture decides, this number is multiplied with it. 1 = exactly like the texture.")
            .showIf([this, ownTexture] { return hasSource(ownTexture); });
    }

    ui::Label& MaterialValues::addText(PropertyList& list, std::string name, std::string text)
    {
        auto& label = list.addRow(std::move(name)).getContent().add<ui::Label>(std::move(text));
        label.setElide(ui::Elide::End);
        label.setStretch(1.0f);
        return label;
    }

    template<typename T>
    void MaterialValues::change(std::string_view label, Member<T> member, const T& value)
    {
        MaterialFile material = m_document.getMaterial();
        material.*member = value;
        m_document.change(label, material);
    }

    void MaterialValues::changeGlow(const Glow& glow)
    {
        m_glow = glow;
        change("Change Glow", &MaterialFile::glow, glow.color * glow.strength);
    }

    void MaterialValues::splitGlow()
    {
        const MaterialFile& material = m_document.getMaterial();

        if(material.glow == m_glow.color * m_glow.strength)
            return;

        m_glow.strength = MaterialGraph::getGlowStrength(material);

        if(m_glow.strength > 0.0f)
            m_glow.color = material.glow / m_glow.strength;
    }
} //namespace vlx::editor
