#include "split_compositor.h"
#include <algorithm>
#include <new>
#include <utility>

namespace tycapture {
RECT split_image_rect(unsigned int width, unsigned int height, unsigned int slots,
                      unsigned int slot, long source_width, long source_height) {
    if ((slots != 1 && slots != 2 && slots != 4) || slot >= slots || !width || !height ||
        width > 16384 || height > 16384 || source_width <= 0 || source_height <= 0) return {};
    const unsigned int columns = slots == 1 ? 1 : 2, rows = slots == 4 ? 2 : 1;
    const unsigned int x0 = width * (slot % columns) / columns, x1 = width * (slot % columns + 1) / columns;
    const unsigned int y0 = height * (slot / columns) / rows, y1 = height * (slot / columns + 1) / rows;
    const unsigned int cw = x1-x0, ch = y1-y0;
    if (!cw || !ch) return {};
    unsigned int tw = cw, th = ch;
    if (static_cast<unsigned long long>(cw)*source_height <= static_cast<unsigned long long>(ch)*source_width)
        th = static_cast<unsigned int>(static_cast<unsigned long long>(cw)*source_height/source_width);
    else tw = static_cast<unsigned int>(static_cast<unsigned long long>(ch)*source_width/source_height);
    tw=(std::max)(1u,tw); th=(std::max)(1u,th);
    const long left=static_cast<long>(x0+(cw-tw)/2), top=static_cast<long>(y0+(ch-th)/2);
    return {left,top,left+static_cast<long>(tw),top+static_cast<long>(th)};
}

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
        for (unsigned int slot = 0; slot < slots; ++slot) {
            const VideoFrame* source = frames[slot];
            if (!source) continue;
            const RECT image=split_image_rect(width,height,slots,slot,source->width,source->height);
            const unsigned int left=static_cast<unsigned int>(image.left), top=static_cast<unsigned int>(image.top);
            const unsigned int target_width=static_cast<unsigned int>(image.right-image.left), target_height=static_cast<unsigned int>(image.bottom-image.top);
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
