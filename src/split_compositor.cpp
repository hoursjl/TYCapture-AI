#include "split_compositor.h"
#include <algorithm>
#include <new>
#include <utility>

namespace tycapture {
HRESULT compose_split_frame(const std::vector<const VideoFrame*>& frames, unsigned int slots,
                            unsigned int width, unsigned int height, VideoFrame& output) {
    if ((slots != 1 && slots != 2 && slots != 4) || frames.size() != slots ||
        !width || !height || width > 16384 || height > 16384 ||
        (slots > 1 && width < 2) || (slots == 4 && height < 2)) return E_INVALIDARG;
    const unsigned long long stride = (static_cast<unsigned long long>(width) * 3 + 3) & ~3ULL;
    if (stride * height > 256ULL * 1024 * 1024) return E_INVALIDARG;
    for (const VideoFrame* frame : frames) {
        if (!frame) continue;
        if (frame->width <= 0 || frame->height <= 0 || frame->stride <= 0 ||
            static_cast<unsigned long long>(frame->width) * 3 > static_cast<unsigned long long>(frame->stride) ||
            static_cast<unsigned long long>(frame->stride) * frame->height > frame->pixels.size()) return E_INVALIDARG;
    }
    try {
        VideoFrame result;
        result.width = static_cast<long>(width); result.height = static_cast<long>(height);
        result.stride = static_cast<long>(stride); result.bottom_up = false;
        result.pixels.assign(static_cast<size_t>(stride * height), 0);
        const unsigned int columns = slots == 1 ? 1 : 2;
        const unsigned int rows = slots == 4 ? 2 : 1;
        for (unsigned int slot = 0; slot < slots; ++slot) {
            const VideoFrame* source = frames[slot];
            if (!source) continue;
            const unsigned int column = slot % columns, row = slot / columns;
            const unsigned int x0 = width * column / columns, x1 = width * (column + 1) / columns;
            const unsigned int y0 = height * row / rows, y1 = height * (row + 1) / rows;
            const unsigned int cell_width = x1 - x0, cell_height = y1 - y0;
            unsigned int target_width = cell_width, target_height = cell_height;
            if (static_cast<unsigned long long>(cell_width) * source->height <= static_cast<unsigned long long>(cell_height) * source->width)
                target_height = static_cast<unsigned int>(static_cast<unsigned long long>(cell_width) * source->height / source->width);
            else target_width = static_cast<unsigned int>(static_cast<unsigned long long>(cell_height) * source->width / source->height);
            target_width = (std::max)(1u, target_width); target_height = (std::max)(1u, target_height);
            const unsigned int left = x0 + (cell_width - target_width) / 2, top = y0 + (cell_height - target_height) / 2;
            for (unsigned int y = 0; y < target_height; ++y) {
                unsigned int source_y = static_cast<unsigned int>(static_cast<unsigned long long>(y) * source->height / target_height);
                if (source->bottom_up) source_y = static_cast<unsigned int>(source->height - 1) - source_y;
                for (unsigned int x = 0; x < target_width; ++x) {
                    const unsigned int source_x = static_cast<unsigned int>(static_cast<unsigned long long>(x) * source->width / target_width);
                    const size_t in = static_cast<size_t>(source_y) * source->stride + static_cast<size_t>(source_x) * 3;
                    const size_t out = static_cast<size_t>(top + y) * result.stride + static_cast<size_t>(left + x) * 3;
                    for (size_t channel = 0; channel < 3; ++channel) result.pixels[out + channel] = source->pixels[in + channel];
                }
            }
        }
        output = std::move(result);
        return S_OK;
    } catch (const std::bad_alloc&) { return E_OUTOFMEMORY; }
}
}
