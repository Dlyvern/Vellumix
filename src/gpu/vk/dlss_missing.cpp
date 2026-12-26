#include "vellumix/gpu/dlss.hpp"

#include "dlss.hpp"

#include "vellumix/core/log.hpp"

namespace vlx::gpu
{
    std::vector<const char*> vk::getDlssExtensions()
    {
        return {};
    }

    struct Dlss::Impl {};

    Dlss::Dlss(std::unique_ptr<Impl> impl) : m_impl(std::move(impl)) {}

    Dlss::~Dlss() = default;

    std::unique_ptr<Dlss> Dlss::create(Device&)
    {
        VLX_WARN("DLSS is not part of this build");
        return nullptr;
    }

    bool Dlss::prepare(CommandList&, const DlssDesc&)
    {
        return false;
    }

    bool Dlss::render(CommandList&, const DlssFrame&)
    {
        return false;
    }

    void Dlss::release() {}
} //namespace vlx::gpu
