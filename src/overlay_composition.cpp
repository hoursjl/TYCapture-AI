#include "overlay_composition.h"
#include <new>
#include <utility>

namespace tycapture {
HRESULT compose_preview_overlay(const OverlayImage* image, unsigned int width, unsigned int height,
                                unsigned char opacity, bool crosshair, OverlayImage& result) {
    const auto output_size = static_cast<unsigned long long>(width) * height * 4;
    if (width < 3 || height < 3 || width > 4096 || height > 4096 || output_size > 64ULL * 1024 * 1024) return E_INVALIDARG;
    if (image && (!image->width || !image->height || image->width > 8192 || image->height > 8192 ||
        static_cast<unsigned long long>(image->width) * image->height * 4 != image->bgra.size())) return E_INVALIDARG;
    try {
        OverlayImage canvas; canvas.width = width; canvas.height = height; canvas.bgra.assign(static_cast<size_t>(output_size), 0);
        if (image) {
            unsigned int w = width, h = height;
            if (static_cast<unsigned long long>(width) * image->height <= static_cast<unsigned long long>(height) * image->width)
                h = static_cast<unsigned int>(static_cast<unsigned long long>(width) * image->height / image->width);
            else w = static_cast<unsigned int>(static_cast<unsigned long long>(height) * image->width / image->height);
            if (!w) w = 1;
            if (!h) h = 1;
            const unsigned int left = (width - w) / 2, top = (height - h) / 2;
            for (unsigned int y = 0; y < h; ++y) for (unsigned int x = 0; x < w; ++x) {
                const auto source_x = static_cast<unsigned int>(static_cast<unsigned long long>(x) * image->width / w);
                const auto source_y = static_cast<unsigned int>(static_cast<unsigned long long>(y) * image->height / h);
                const size_t src = (static_cast<size_t>(source_y) * image->width + source_x) * 4;
                const size_t dst = (static_cast<size_t>(top + y) * width + left + x) * 4;
                const auto alpha = static_cast<unsigned char>((static_cast<unsigned int>(image->bgra[src + 3]) * opacity + 127) / 255);
                if (alpha) for (size_t i = 0; i < 3; ++i) canvas.bgra[dst + i] = image->bgra[src + i];
                canvas.bgra[dst + 3] = alpha;
            }
        }
        if (crosshair) {
            const unsigned int center_x = width / 2, center_y = height / 2;
            for (unsigned int y = 0; y < height; ++y) for (unsigned int x = 0; x < width; ++x) {
                if (x + 1 < center_x || x > center_x + 1) {
                    if (y + 1 < center_y || y > center_y + 1) continue;
                }
                const unsigned char color = x == center_x || y == center_y ? 255 : 0;
                const size_t pos = (static_cast<size_t>(y) * width + x) * 4;
                canvas.bgra[pos] = canvas.bgra[pos + 1] = canvas.bgra[pos + 2] = color;
                canvas.bgra[pos + 3] = 255;
            }
        }
        result = std::move(canvas);
        return S_OK;
    } catch (const std::bad_alloc&) { return E_OUTOFMEMORY; }
}
}
