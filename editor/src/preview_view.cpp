#include "preview_view.hpp"

#include "vellumix/ui/canvas.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <optional>
#include <utility>

namespace vlx::editor
{
    static constexpr float k_highestLight = 90.0f;
    static constexpr float k_lowestLight = 5.0f;

    class PreviewView::Picture : public ui::Widget
    {
    public:
        Picture(engine::PreviewLight& light, float scale) : m_light(light), m_scale(scale)
        {
            setTooltip("Drag to move the light");
        }

        gpu::Extent2D getPixels() const
        {
            const math::Vec2 pixels = glm::max(glm::round(getSize() * m_scale), math::Vec2(0.0f));
            return {static_cast<uint32_t>(pixels.x), static_cast<uint32_t>(pixels.y)};
        }

        void show(const engine::MaterialPreview* preview)
        {
            const gpu::Texture* picture = preview ? preview->getPicture() : nullptr;
            const std::optional<uint32_t> texture = picture ? std::optional(picture->getIndex()) : std::nullopt;

            if(texture == m_texture)
                return;

            const gpu::Extent2D extent = preview ? preview->getPictureSize() : gpu::Extent2D{};
            m_texture = texture;
            m_textureSize = math::Vec2(extent.width, extent.height) / m_scale;
            requestRedraw();
        }

    protected:
        void onDraw(ui::Canvas& canvas) override
        {
            if(!m_texture)
                return;

            const math::Vec2 origin = getRootPosition();
            const math::Vec2 corner = glm::round((origin + (getSize() - m_textureSize) * 0.5f) * m_scale) / m_scale;
            canvas.drawTexture(*m_texture, corner - origin, m_textureSize, getTheme().radius);
        }

        void onMousePress(math::Vec2 position) override
        {
            m_mouse = position;
            m_dragging = true;
        }

        void onMouseRelease(bool inside) override
        {
            m_dragging = false;
        }

        void onMouseMove(math::Vec2 position) override
        {
            constexpr float k_degreesPerPoint = 0.6f;
            constexpr float k_fullTurn = 360.0f;

            const math::Vec2 moved = (position - m_mouse) * k_degreesPerPoint;
            m_mouse = position;

            if(!m_dragging)
                return;

            m_light.direction = std::remainder(m_light.direction + moved.x, k_fullTurn);
            m_light.height = std::clamp(m_light.height - moved.y, k_lowestLight, k_highestLight);
        }

    private:
        engine::PreviewLight& m_light;
        float m_scale{1.0f};
        std::optional<uint32_t> m_texture;
        math::Vec2 m_textureSize{0.0f};
        math::Vec2 m_mouse{0.0f};
        bool m_dragging{false};
    };

    PreviewView::PreviewView(const PreviewDesc& desc) : m_desc(desc)
    {
        constexpr float k_gap = 8.0f;
        constexpr float k_nameWidth = 80.0f;

        setLayout({ui::Direction::Column, k_gap});

        m_picture = &add<Picture>(m_light, m_desc.scale);
        m_picture->setStretch(1.0f);

        m_properties = &add<PropertyList>(k_nameWidth);
        m_properties->addNumber("Direction", {.min = -180.0f, .max = 180.0f, .speed = 1.0f, .decimals = 0, .suffix = "\xC2\xB0"}, makeProperty(m_light.direction))
            .describe("Where the light comes from. 0 = from you, 90 = from the right, 180 = from behind the ball.");
        m_properties->addNumber("Height", {.min = k_lowestLight, .max = k_highestLight, .speed = 0.5f, .decimals = 0, .suffix = "\xC2\xB0"}, makeProperty(m_light.height))
            .describe("How high the light stands. 90 = straight above the ball.");
        m_properties->addNumber("Strength", {.min = 0.0f, .max = 5.0f, .speed = 0.01f}, makeProperty(m_light.strength))
            .describe("How bright the light is. 0 = only the soft light of the room.");
    }

    void PreviewView::open(const engine::assets::MaterialFile& material, std::shared_ptr<const engine::MaterialProgram> program)
    {
        m_material = material;
        m_program = std::move(program);

        if(m_preview)
            m_preview->open(m_material, m_program);
    }

    void PreviewView::setMaterial(const engine::assets::MaterialFile& material, std::shared_ptr<const engine::MaterialProgram> program)
    {
        m_material = material;
        m_program = std::move(program);

        if(m_preview)
            m_preview->setMaterial(m_material, m_program);
    }

    void PreviewView::setRunning(bool running)
    {
        if(running == isRunning())
            return;

        if(!running)
        {
            m_preview.reset();
            m_picture->show(nullptr);
            return;
        }

        m_preview = std::make_unique<engine::MaterialPreview>(m_desc.device, m_desc.threadPool, m_desc.database);
        m_preview->open(m_material, m_program);
    }

    bool PreviewView::isRunning() const
    {
        return m_preview != nullptr;
    }

    void PreviewView::update()
    {
        m_properties->update();

        if(!m_preview)
            return;

        m_preview->setLook({m_light, m_desc.settings.emissiveStrength, m_desc.settings.tonemapCurve});
        m_preview->setSize(m_picture->getPixels());
        m_preview->advance(takePassedSeconds());
        m_preview->update();
        m_picture->show(m_preview.get());
    }

    float PreviewView::takePassedSeconds()
    {
        constexpr float k_longestStep = 0.1f;

        const Clock::time_point now = Clock::now();
        const float seconds = std::chrono::duration<float>(now - std::exchange(m_lastUpdate, now)).count();
        return std::min(seconds, k_longestStep);
    }

    void PreviewView::render(gpu::CommandList& commands, engine::MaterialPreviewRenderer& renderer)
    {
        if(m_preview)
            renderer.render(commands, *m_preview);
    }
} //namespace vlx::editor
