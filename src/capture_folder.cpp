#include "capture_folder.h"
#include <pathcch.h>
#include <shlwapi.h>
#include <new>
#include <vector>

namespace tycapture {

HRESULT capture_folder(const std::wstring& file, IShellItem** folder) {
    if (!folder) return E_POINTER;
    *folder = nullptr;
    if (file.empty() || file.find(L'\0') != std::wstring::npos || PathIsRelativeW(file.c_str())) return E_INVALIDARG;
    try {
        std::vector<wchar_t> parent(file.begin(), file.end());
        parent.push_back(L'\0');
        HRESULT hr = PathCchRemoveFileSpec(parent.data(), parent.size());
        if (FAILED(hr) || hr == S_FALSE) return E_INVALIDARG;
        IShellItem* item = nullptr;
        hr = SHCreateItemFromParsingName(parent.data(), nullptr, IID_PPV_ARGS(&item));
        SFGAOF attributes = 0;
        if (SUCCEEDED(hr)) hr = item->GetAttributes(SFGAO_FOLDER | SFGAO_FILESYSTEM, &attributes);
        if (SUCCEEDED(hr) && (attributes & (SFGAO_FOLDER | SFGAO_FILESYSTEM)) != (SFGAO_FOLDER | SFGAO_FILESYSTEM)) hr = HRESULT_FROM_WIN32(ERROR_DIRECTORY);
        if (FAILED(hr)) { if (item) item->Release(); return hr; }
        *folder = item;
        return S_OK;
    } catch (const std::bad_alloc&) { return E_OUTOFMEMORY; }
}

}
