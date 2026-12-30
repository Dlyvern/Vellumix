#include "texture_field.hpp"

#include "vellumix/core/path.hpp"
#include "vellumix/ui/bitmap.hpp"
#include "vellumix/ui/canvas.hpp"

#include <memory>
#include <utility>

namespace vlx::editor
{
    using engine::assets::AssetReference;

    class TextureField::Picture : public ui::Widget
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

    TextureField::TextureField(const engine::assets::AssetDatabase& database, const TexturePictures& pictures, AssetPictures& assetPictures, float nameWidth) : m_database(database), m_pictures(pictures)
    {
        constexpr float k_gap = 8.0f;

        setLayout({ui::Direction::Column, k_gap});

        m_picture = &add<Picture>();
        m_picture->onClicked = [this] { choose(); };

        m_choice = &add<ui::Button>("");
        m_choice->setElide(ui::Elide::Middle);
        m_choice->onClicked = [this] { choose(); };

        m_picker = &m_choice->add<TexturePicker>(m_database, assetPictures);
        m_picker->onPicked = [this](const std::filesystem::path& file)
        {
            if(onPicked)
                onPicked(file);
        };

        m_properties = &add<PropertyList>(nameWidth);
        m_size = &addLabel("Size");
        m_folder = &addLabel("Folder");
        m_folder->setElide(ui::Elide::Start);
    }

    void TextureField::update()
    {
        m_properties->update();

        if(const std::optional<AssetReference> texture = getTexture ? getTexture() : std::nullopt)
            show(*texture);
    }

    void TextureField::updatePicker()
    {
        m_picker->update();
    }

    PropertyList& TextureField::getProperties()
    {
        return *m_properties;
    }

    ui::Label& TextureField::addLabel(std::string name)
    {
        auto& label = m_properties->addRow(std::move(name)).getContent().add<ui::Label>("");
        label.setElide(ui::Elide::End);
        label.setStretch(1.0f);
        return label;
    }

    void TextureField::choose()
    {
        const std::optional<AssetReference> texture = getTexture ? getTexture() : std::nullopt;
        m_picker->setFile(texture ? m_database.findPath(*texture) : std::nullopt);
        m_picker->openBelow();
    }

    void TextureField::show(const AssetReference& texture)
    {
        const std::optional<std::filesystem::path> file = m_database.findPath(texture);
        const std::filesystem::path shown = file ? file->lexically_relative(m_database.getRoot()) : core::fromUtf8(texture.lastPath);
        const TexturePictures::Picture* pictures = m_pictures.find(texture);
        const std::string tooltip = m_pictures.describe(texture) + "\nClick to use another texture";

        m_picture->show(pictures ? pictures->large : nullptr);
        m_picture->setTooltip(tooltip);
        m_choice->setText((file ? "" : "Missing: ") + core::toUtf8(shown.filename()));
        m_choice->setTooltip(tooltip);
        m_size->setText(m_pictures.getSizeText(texture));
        m_folder->setText(core::toUtf8(shown.parent_path().generic_u8string()));
        m_folder->setTooltip(m_folder->getText());
    }
} //namespace vlx::editor
