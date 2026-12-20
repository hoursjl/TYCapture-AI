#pragma once

#include "preview.h"
#include <algorithm>
#include <new>

namespace tycapture {

// Preserve the source point under the cursor as the available crop span changes.
inline double anchored_zoom_focus(double focus, double pointer, unsigned int from, unsigned int to) {
    if (from == to || to == 100) return focus;
    if (from == 100) return pointer;
    return std::clamp(pointer + (focus - pointer) * (1.0 - 100.0 / from) / (1.0 - 100.0 / to), 0.0, 1.0);
}

// Keep the output dimensions and orientation unchanged for downstream consumers.
inline HRESULT zoom_frame(VideoFrame& frame, unsigned int percent,
                          double focus_x = 0.5, double focus_y = 0.5) {
    if (percent < 100 || percent > 400 || frame.width < 2 || frame.height < 2 ||
        frame.stride < static_cast<long long>(frame.width) * 3 ||
        static_cast<unsigned long long>(frame.stride) * frame.height > frame.pixels.size()) return E_INVALIDARG;
    if (percent == 100) return S_OK;
    if (!(focus_x >= 0.0 && focus_x <= 1.0)) focus_x = 0.5;
    if (!(focus_y >= 0.0 && focus_y <= 1.0)) focus_y = 0.5;
    const long width = (std::max)(2L, static_cast<long>(static_cast<long long>(frame.width) * 100 / percent));
    const long height = (std::max)(2L, static_cast<long>(static_cast<long long>(frame.height) * 100 / percent));
    // Pin the focused source point instead of always cropping from the center.
    long left = static_cast<long>(focus_x * (frame.width - width));
    long top = static_cast<long>(focus_y * (frame.height - height));
    left = (std::max)(0L, (std::min)(left, frame.width - width));
    top = (std::max)(0L, (std::min)(top, frame.height - height));
    const long first_row = frame.bottom_up ? frame.height - top - height : top;
    try {
        std::vector<unsigned char> output(frame.pixels.size(), 0);
        for (long y = 0; y < frame.height; ++y) {
            const long source_y = first_row + static_cast<long>(static_cast<long long>(y) * height / frame.height);
            for (long x = 0; x < frame.width; ++x) {
                const long source_x = left + static_cast<long>(static_cast<long long>(x) * width / frame.width);
                const size_t source = static_cast<size_t>(source_y) * frame.stride + static_cast<size_t>(source_x) * 3;
                const size_t dest = static_cast<size_t>(y) * frame.stride + static_cast<size_t>(x) * 3;
                std::copy_n(frame.pixels.data() + source, 3, output.data() + dest);
            }
        }
        frame.pixels.swap(output);
    } catch (const std::bad_alloc&) { return E_OUTOFMEMORY; }
    return S_OK;
}

}
