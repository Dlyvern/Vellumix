#include "vellumix/platform/file_dialog.hpp"

#include "vellumix/core/log.hpp"
#include "vellumix/core/path.hpp"
#include "vellumix/platform/window.hpp"

#ifndef NOMINMAX
#define NOMINMAX
#endif

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif

#include <windows.h>
#include <objbase.h>
#include <shobjidl.h>
#include <wrl/client.h>

namespace vlx::platform
{
    std::optional<std::filesystem::path> FileDialog::show(const Window& owner, Target target, const std::filesystem::path& startFolder) const
    {
        using Microsoft::WRL::ComPtr;

        struct ComScope
        {
            const HRESULT result{CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE)};

            ~ComScope()
            {
                if(SUCCEEDED(result))
                    CoUninitialize();
            }
        };

        const ComScope com;
        ComPtr<IFileOpenDialog> dialog;

        if(const HRESULT result = CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&dialog)); FAILED(result))
        {
            VLX_ERROR("Failed to open the file window, error {:#x}", static_cast<unsigned long>(result));
            return std::nullopt;
        }

        dialog->SetTitle(core::fromUtf8(m_title).c_str());

        FILEOPENDIALOGOPTIONS options = 0;
        dialog->GetOptions(&options);
        options |= FOS_FORCEFILESYSTEM | FOS_FILEMUSTEXIST | FOS_NOCHANGEDIR;

        if(target == Target::Folder)
            options |= FOS_PICKFOLDERS;

        dialog->SetOptions(options);

        if(!startFolder.empty())
        {
            const std::filesystem::path path = std::filesystem::path(startFolder).make_preferred();
            ComPtr<IShellItem> folder;

            if(SUCCEEDED(SHCreateItemFromParsingName(path.c_str(), nullptr, IID_PPV_ARGS(&folder))))
                dialog->SetFolder(folder.Get());
        }

        if(target == Target::File && !m_extensions.empty())
        {
            std::string pattern;

            for(const std::string& extension : m_extensions)
                pattern += (pattern.empty() ? "*" : ";*") + extension;

            const std::wstring name = core::fromUtf8(m_typeName).wstring();
            const std::wstring filter = core::fromUtf8(pattern).wstring();
            const COMDLG_FILTERSPEC type{name.c_str(), filter.c_str()};
            dialog->SetFileTypes(1, &type);
        }

        if(const HRESULT result = dialog->Show(static_cast<HWND>(owner.nativeHandle().hwnd)); FAILED(result))
        {
            if(result != HRESULT_FROM_WIN32(ERROR_CANCELLED))
                VLX_ERROR("Failed to show the file window, error {:#x}", static_cast<unsigned long>(result));

            return std::nullopt;
        }

        ComPtr<IShellItem> item;
        PWSTR text = nullptr;

        if(FAILED(dialog->GetResult(&item)) || FAILED(item->GetDisplayName(SIGDN_FILESYSPATH, &text)))
        {
            VLX_ERROR("The chosen file or folder has no path on this computer");
            return std::nullopt;
        }

        std::filesystem::path path(text);
        CoTaskMemFree(text);
        return path;
    }
} //namespace vlx::platform
