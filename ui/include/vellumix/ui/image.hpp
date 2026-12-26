#ifndef VLX_UI_IMAGE_HPP
#define VLX_UI_IMAGE_HPP

#include "bitmap.hpp"
#include "widget.hpp"

#include <memory>
#include <optional>
#include <string>

namespace vlx::ui
{
    class Image : public Widget
    {
    public:
        void setBitmap(std::shared_ptr<const Bitmap> bitmap);
        void setPlaceholder(std::string text);
        void setRadius(float radius);

        const Bitmap* getBitmap() const;
        const std::string& getPlaceholder() const;
        std::string getPlaceholderLetter() const;
        float getRadius() const;

    protected:
        void onDraw(Canvas& canvas) override;

    private:
        void drawPlaceholder(Canvas& canvas) const;

        std::shared_ptr<const Bitmap> m_bitmap;
        std::string m_placeholder;
        std::optional<float> m_radius;
    };
} //namespace vlx::ui

#endif //VLX_UI_IMAGE_HPP
