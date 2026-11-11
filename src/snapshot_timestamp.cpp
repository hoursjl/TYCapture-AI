#include "snapshot_timestamp.h"
#include <algorithm>
#include <cstring>

namespace tycapture {
HRESULT stamp_snapshot_time(VideoFrame& frame) {
    if (frame.width <= 0 || frame.height <= 0 || frame.stride <= 0 || !frame.received_utc) return E_INVALIDARG;
    const auto stride = (static_cast<unsigned long long>(frame.width) * 3 + 3) & ~3ULL;
    const auto total = stride * static_cast<unsigned long long>(frame.height);
    if (stride != static_cast<unsigned long long>(frame.stride) || total > 256ULL * 1024 * 1024 || total > frame.pixels.size()) return E_INVALIDARG;
    ULARGE_INTEGER value{}; value.QuadPart = frame.received_utc;
    FILETIME utc{value.LowPart, value.HighPart}, local{}; SYSTEMTIME time{};
    if (!FileTimeToLocalFileTime(&utc, &local) || !FileTimeToSystemTime(&local, &time)) return E_INVALIDARG;
    wchar_t text[32]{};
    if (swprintf_s(text, L"%04u-%02u-%02u %02u:%02u:%02u", time.wYear, time.wMonth, time.wDay, time.wHour, time.wMinute, time.wSecond) < 0) return E_FAIL;
    HDC dc = CreateCompatibleDC(nullptr);
    if (!dc) return E_OUTOFMEMORY;
    BITMAPINFO info{};
    info.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    info.bmiHeader.biWidth = frame.width; info.bmiHeader.biHeight = -frame.height;
    info.bmiHeader.biPlanes = 1; info.bmiHeader.biBitCount = 24; info.bmiHeader.biCompression = BI_RGB;
    void* pixels = nullptr;
    HBITMAP bitmap = CreateDIBSection(dc, &info, DIB_RGB_COLORS, &pixels, nullptr, 0);
    HGDIOBJ old_bitmap = bitmap ? SelectObject(dc, bitmap) : nullptr;
    const int font_height = (std::max)(12L, (std::min)(36L, frame.height / 28));
    HFONT font = CreateFontW(-font_height, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                             OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY, FF_DONTCARE, L"Segoe UI");
    HGDIOBJ old_font = font ? SelectObject(dc, font) : nullptr;
    HRESULT hr = bitmap && pixels && old_bitmap && old_bitmap != HGDI_ERROR && font && old_font && old_font != HGDI_ERROR ? S_OK : E_OUTOFMEMORY;
    SIZE extent{};
    if (SUCCEEDED(hr) && !GetTextExtentPoint32W(dc, text, static_cast<int>(wcslen(text)), &extent)) hr = E_FAIL;
    const int margin = (std::max)(2L, frame.height / 100);
    if (SUCCEEDED(hr) && (extent.cx + margin * 2 > frame.width || extent.cy + margin * 2 > frame.height)) hr = HRESULT_FROM_WIN32(ERROR_INSUFFICIENT_BUFFER);
    if (SUCCEEDED(hr)) {
        auto* target = static_cast<unsigned char*>(pixels);
        for (long y = 0; y < frame.height; ++y) {
            const long source_y = frame.bottom_up ? frame.height - y - 1 : y;
            std::memcpy(target + static_cast<size_t>(y) * frame.stride, frame.pixels.data() + static_cast<size_t>(source_y) * frame.stride, frame.stride);
        }
        SetTextColor(dc, RGB(255, 255, 255)); SetBkColor(dc, RGB(0, 0, 0)); SetBkMode(dc, OPAQUE);
        if (!TextOutW(dc, margin, frame.height - margin - extent.cy, text, static_cast<int>(wcslen(text))) || !GdiFlush()) hr = E_FAIL;
        if (SUCCEEDED(hr)) for (long y = 0; y < frame.height; ++y) {
            const long target_y = frame.bottom_up ? frame.height - y - 1 : y;
            std::memcpy(frame.pixels.data() + static_cast<size_t>(target_y) * frame.stride, target + static_cast<size_t>(y) * frame.stride, frame.stride);
        }
    }
    if (old_font && old_font != HGDI_ERROR) SelectObject(dc, old_font);
    if (font) DeleteObject(font);
    if (old_bitmap && old_bitmap != HGDI_ERROR) SelectObject(dc, old_bitmap);
    if (bitmap) DeleteObject(bitmap);
    DeleteDC(dc);
    return hr;
}
}
