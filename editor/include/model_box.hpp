#ifndef VLX_EDITOR_MODEL_BOX_HPP
#define VLX_EDITOR_MODEL_BOX_HPP

#include "vellumix/math/math.hpp"
#include "vellumix/ui/widget.hpp"

namespace vlx::editor
{
    class ModelBox : public ui::Widget
    {
    public:
        void setModelSize(math::Vec3 size);

    protected:
        void onDraw(ui::Canvas& canvas) override;

    private:
        math::Vec3 m_modelSize{0.0f};
    };
} //namespace vlx::editor

#endif //VLX_EDITOR_MODEL_BOX_HPP
