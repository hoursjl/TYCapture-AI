#include "clipboard_image.h"
#include <cstring>

namespace tycapture {

HRESULT make_clipboard_dib(const VideoFrame& frame, HGLOBAL* output) {
    if (!output) return E_POINTER;
    *output = nullptr;
    if (frame.width <= 0 || frame.height <= 0 || frame.stride <= 0) return E_INVALIDARG;
    const auto row = static_cast<unsigned long long>(frame.width) * 3;
    const auto size = static_cast<unsigned long long>(frame.stride) * frame.height;
    if (frame.stride != ((row + 3) & ~3ULL) || size > 256ULL * 1024 * 1024 || size > frame.pixels.size()) return E_INVALIDARG;
    HGLOBAL memory = GlobalAlloc(GMEM_MOVEABLE | GMEM_ZEROINIT, sizeof(BITMAPINFOHEADER) + static_cast<size_t>(size));
    if (!memory) return E_OUTOFMEMORY;
    auto* bytes = static_cast<unsigned char*>(GlobalLock(memory));
    if (!bytes) { GlobalFree(memory); return E_OUTOFMEMORY; }
    auto* header = reinterpret_cast<BITMAPINFOHEADER*>(bytes);
    header->biSize = sizeof(*header);
    header->biWidth = frame.width;
    header->biHeight = frame.bottom_up ? frame.height : -frame.height;
    header->biPlanes = 1;
    header->biBitCount = 24;
    header->biCompression = BI_RGB;
    header->biSizeImage = static_cast<DWORD>(size);
    std::memcpy(bytes + sizeof(*header), frame.pixels.data(), static_cast<size_t>(size));
    GlobalUnlock(memory);
    *output = memory;
    return S_OK;
}

HRESULT copy_frame_to_clipboard(HWND owner, const VideoFrame& frame) {
    if (!owner || !IsWindow(owner)) return E_INVALIDARG;
    HGLOBAL memory = nullptr;
    HRESULT hr = make_clipboard_dib(frame, &memory);
    if (FAILED(hr)) return hr;
    if (!OpenClipboard(owner)) { GlobalFree(memory); return HRESULT_FROM_WIN32(ERROR_ACCESS_DENIED); }
    if (!EmptyClipboard() || !SetClipboardData(CF_DIB, memory)) {
        hr = E_FAIL;
        GlobalFree(memory);
    }
    CloseClipboard();
    return hr;
}

}
