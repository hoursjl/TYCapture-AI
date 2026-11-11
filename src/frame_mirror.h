#pragma once

#include "preview.h"
#include <algorithm>

namespace tycapture {

// Preserve row order, padding, and frame metadata while reversing pixels.
inline HRESULT mirror_frame_horizontal(VideoFrame& frame) {
    if (frame.width <= 0 || frame.height <= 0 || frame.stride <= 0 ||
        static_cast<long long>(frame.stride) < static_cast<long long>(frame.width) * 3 ||
        static_cast<unsigned long long>(frame.stride) * frame.height > frame.pixels.size()) return E_INVALIDARG;
    for (long y = 0; y < frame.height; ++y) {
        auto* row = frame.pixels.data() + static_cast<size_t>(y) * frame.stride;
        for (long left = 0, right = frame.width - 1; left < right; ++left, --right)
            for (int channel = 0; channel < 3; ++channel)
                std::swap(row[static_cast<size_t>(left) * 3 + channel], row[static_cast<size_t>(right) * 3 + channel]);
    }
    return S_OK;
}

}
