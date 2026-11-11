#include "paused_render.h"
#include "overlay_composition.h"
#include <algorithm>

namespace tycapture {
bool draw_paused_frame(HDC dc, const RECT& bounds, const RECT& target, const VideoFrame* frame, bool zoomed) {
    return draw_paused_frame(dc, bounds, target, frame, zoomed ? 200u : 100u);
}

bool draw_paused_frame(HDC dc, const RECT& bounds, const RECT& target, const VideoFrame* frame, unsigned int zoom_percent,
                       double focus_x, double focus_y) {
    if (!dc || !FillRect(dc, &bounds, static_cast<HBRUSH>(GetStockObject(BLACK_BRUSH)))) return false;
    if (!frame) return true;
    if (frame->width <= 0 || frame->height <= 0 || frame->stride <= 0 || target.right <= target.left || target.bottom <= target.top) return false;
    const auto row = static_cast<unsigned long long>(frame->width) * 3;
    const auto size = static_cast<unsigned long long>(frame->stride) * frame->height;
    if (frame->stride != ((row + 3) & ~3ULL) || size > frame->pixels.size()) return false;
    BITMAPINFO info{};
    info.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    info.bmiHeader.biWidth = frame->width;
    info.bmiHeader.biHeight = frame->bottom_up ? frame->height : -frame->height;
    info.bmiHeader.biPlanes = 1;
    info.bmiHeader.biBitCount = 24;
    info.bmiHeader.biCompression = BI_RGB;
    SetStretchBltMode(dc, HALFTONE);
    zoom_percent = (std::max)(100u, (std::min)(400u, zoom_percent));
    const int source_width = (std::max)(2, static_cast<int>(static_cast<long long>(frame->width) * 100 / zoom_percent));
    const int source_height = (std::max)(2, static_cast<int>(static_cast<long long>(frame->height) * 100 / zoom_percent));
    if (source_width <= 0 || source_height <= 0) return false;
    if (!(focus_x >= 0.0 && focus_x <= 1.0)) focus_x = 0.5;
    if (!(focus_y >= 0.0 && focus_y <= 1.0)) focus_y = 0.5;
    const int span_left = static_cast<int>(frame->width - source_width);
    const int span_top = static_cast<int>(frame->height - source_height);
    int source_left = static_cast<int>(focus_x * span_left);
    source_left = (std::max)(0, (std::min)(source_left, span_left));
    int source_top = static_cast<int>(focus_y * span_top);
    source_top = (std::max)(0, (std::min)(source_top, span_top));
    // StretchDIBits source coordinates start at the lower edge.
    const int source_y = frame->height - source_top - source_height;
    const int lines = StretchDIBits(dc, target.left, target.top, target.right - target.left, target.bottom - target.top,
        source_left, source_y, source_width, source_height,
        frame->pixels.data(), &info, DIB_RGB_COLORS, SRCCOPY);
    return lines != 0 && lines != GDI_ERROR;
}

bool draw_paused_picture(HDC dc, const RECT& target, long video_width, long video_height, const OverlayImage& image, unsigned char opacity) {
    if (!dc || target.right <= target.left || target.bottom <= target.top || video_width < 3 || video_height < 3) return false;
    const auto largest = (std::max)(video_width, video_height);
    const unsigned int width = static_cast<unsigned int>((std::max)(3LL, static_cast<long long>(video_width) * (std::min)(largest, 1024L) / largest));
    const unsigned int height = static_cast<unsigned int>((std::max)(3LL, static_cast<long long>(video_height) * (std::min)(largest, 1024L) / largest));
    OverlayImage canvas;
    if (FAILED(compose_preview_overlay(&image, width, height, opacity, false, canvas))) return false;
    HDC source = CreateCompatibleDC(dc);
    if (!source) return false;
    BITMAPINFO info{};
    info.bmiHeader.biSize = sizeof(BITMAPINFOHEADER); info.bmiHeader.biWidth = static_cast<LONG>(width); info.bmiHeader.biHeight = -static_cast<LONG>(height);
    info.bmiHeader.biPlanes = 1; info.bmiHeader.biBitCount = 32; info.bmiHeader.biCompression = BI_RGB;
    void* bits = nullptr;
    HBITMAP bitmap = CreateDIBSection(source, &info, DIB_RGB_COLORS, &bits, nullptr, 0);
    HGDIOBJ old = bitmap ? SelectObject(source, bitmap) : nullptr;
    bool ok = bitmap && bits && old && old != HGDI_ERROR;
    if (ok) {
        auto* output = static_cast<unsigned char*>(bits);
        for (size_t i = 0; i < canvas.bgra.size(); i += 4) {
            const unsigned int alpha = canvas.bgra[i + 3];
            for (size_t c = 0; c < 3; ++c) output[i + c] = static_cast<unsigned char>((canvas.bgra[i + c] * alpha + 127) / 255);
            output[i + 3] = static_cast<unsigned char>(alpha);
        }
        BLENDFUNCTION blend{AC_SRC_OVER, 0, 255, AC_SRC_ALPHA};
        ok = AlphaBlend(dc, target.left, target.top, target.right - target.left, target.bottom - target.top,
                        source, 0, 0, static_cast<int>(width), static_cast<int>(height), blend) != FALSE;
    }
    if (old && old != HGDI_ERROR) SelectObject(source, old);
    if (bitmap) DeleteObject(bitmap);
    DeleteDC(source);
    return ok;
}
}
