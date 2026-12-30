#include "icon_field.hpp"

#include "file_picker.hpp"
#include "icons.hpp"

#include "engine/assets/texture_data.hpp"

#include "vellumix/core/path.hpp"
#include "vellumix/ui/bitmap.hpp"
#include "vellumix/ui/canvas.hpp"

#include <algorithm>
#include <chrono>
#include <format>
#include <memory>
#include <optional>
#include <utility>
#include <vector>

namespace vlx::editor
{
    using engine::assets::AssetId;

    static constexpr float k_side = 28.0f;

    class IconField::Picture : public ui::Widget
    {
    public:
        Picture()
        {
            setSize({k_side, 0.0f});
        }

        void show(const GameIcon& icon)
        {
            constexpr uint32_t k_sharpSide = 64;

            const auto found = std::ranges::find(icon.pictures, k_sharpSide, &platform::IconPicture::side);
            m_bitmap = found != icon.pictures.end() ? ui::Bitmap::create(found->side, found->side, found->pixels) : nullptr;
            setVisible(m_bitmap != nullptr);
            requestRedraw();
        }

    protected:
        void onDraw(ui::Canvas& canvas) override
        {
            if(m_bitmap)
                canvas.drawBitmapFitted(*m_bitmap, {}, getSize());
        }

    private:
        std::unique_ptr<ui::Bitmap> m_bitmap;
    };

    class IconField::Picker : public FilePicker
    {
    public:
        Picker(const engine::assets::AssetDatabase& database, AssetPictures& pictures) : FilePicker(database, pictures, {"Search pictures...", "No pictures in this project yet", icons::drawTexture, true, k_width})
        {

        }

    protected:
        std::vector<std::filesystem::path> findFiles(const engine::assets::AssetDatabase& database) const override
        {
            std::vector<std::filesystem::path> files;

            database.eachTexture([&files](const std::filesystem::path& path)
            {
                if(engine::assets::isImage(path))
                    files.push_back(path);
            });

            return files;
        }

    private:
        static constexpr float k_width = 464.0f;
    };

    IconField::IconField(core::ThreadPool& threadPool, engine::assets::AssetDatabase& database, AssetPictures& assetPictures) : m_threadPool(threadPool), m_database(database)
    {
        constexpr float k_gap = 8.0f;

        setLayout({ui::Direction::Row, k_gap});

        m_picture = &add<Picture>();

        m_choice = &add<ui::Button>("");
        m_choice->setElide(ui::Elide::Middle);
        m_choice->setStretch(1.0f);
        m_choice->setTooltip("Click to choose a picture of this project, best a square PNG with 256 x 256 or more.\nA new picture has to lie in the folder \"assets\" of the project.");
        m_choice->onClicked = [this] { choose(); };

        m_picker = &m_choice->add<Picker>(m_database, assetPictures);
        m_picker->onPicked = [this](const std::filesystem::path& file)
        {
            if(const std::optional<AssetId> id = m_database.getOrCreateTextureId(file))
                pick(*id);
        };

        m_state = &add<ui::Label>("");

        m_remove = &add<ui::Button>("");
        m_remove->setIcon(icons::drawReset);
        m_remove->setSize({k_side, 0.0f});
        m_remove->setTooltip("Back to the icon of Windows");
        m_remove->onClicked = [this] { pick({}); };

        setIcon({});
    }

    void IconField::setIcon(AssetId id)
    {
        const std::optional<std::filesystem::path> file = id.isValid() ? m_database.findPath(id) : std::nullopt;

        m_id = id;
        m_icon = {};
        m_loading = {};
        m_picture->show(m_icon);
        m_remove->setVisible(id.isValid());

        if(file)
        {
            m_loading = m_threadPool.submit([path = *file] { return GameIcon::load(path); });
            m_choice->setText(core::toUtf8(file->filename()));
            show("Loading...", ui::TextStyle::Dim);
            return;
        }

        m_choice->setText("Choose a picture...");
        show(id.isValid() ? "The chosen picture is missing" : "", ui::TextStyle::Warning);
    }

    void IconField::update()
    {
        m_picker->update();

        if(!isLoading() || m_loading.wait_for(std::chrono::seconds(0)) != std::future_status::ready)
            return;

        m_icon = m_loading.get();
        m_picture->show(m_icon);

        const std::string size = std::format("{} x {}", m_icon.sourceWidth, m_icon.sourceHeight);

        if(m_icon.pictures.empty())
            show("Not readable, use a PNG", ui::TextStyle::Warning);
        else if(std::max(m_icon.sourceWidth, m_icon.sourceHeight) < GameIcon::k_largestSide)
            show(size + ", better 256 x 256", ui::TextStyle::Warning);
        else
            show(size, ui::TextStyle::Dim);
    }

    bool IconField::isLoading() const
    {
        return m_loading.valid();
    }

    bool IconField::isMissing() const
    {
        return m_id.isValid() && !isLoading() && m_icon.pictures.empty();
    }

    const GameIcon& IconField::getIcon() const
    {
        return m_icon;
    }

    void IconField::choose()
    {
        m_database.scan(m_database.getRoot());
        m_picker->setFile(m_id.isValid() ? m_database.findPath(m_id) : std::nullopt);
        m_picker->openBelow();
    }

    void IconField::pick(AssetId id)
    {
        setIcon(id);

        if(onPicked)
            onPicked(id);
    }

    void IconField::show(std::string state, ui::TextStyle style)
    {
        m_state->setStyle(style);
        m_state->setVisible(!state.empty());
        m_state->setText(std::move(state));
    }
} //namespace vlx::editor
