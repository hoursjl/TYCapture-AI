#include "frame_crop.h"
#include <algorithm>
#include <new>
#include <utility>

namespace tycapture {
HRESULT crop_frame(const VideoFrame& frame, const RECT& roi, VideoFrame& output) {
    if (frame.width <= 0 || frame.height <= 0 || frame.stride <= 0 ||
        static_cast<long long>(frame.width) * 3 > frame.stride ||
        static_cast<unsigned long long>(frame.stride) * frame.height > frame.pixels.size() ||
        roi.left < 0 || roi.top < 0 || roi.right > frame.width || roi.bottom > frame.height ||
        roi.right <= roi.left || roi.bottom <= roi.top) return E_INVALIDARG;
    const long width = roi.right - roi.left, height = roi.bottom - roi.top;
    const auto stride = (static_cast<unsigned long long>(width) * 3 + 3) & ~3ULL;
    if (stride * height > 256ULL * 1024 * 1024) return E_INVALIDARG;
    try {
        VideoFrame result;
        result.width = width; result.height = height; result.stride = static_cast<long>(stride);
        result.sequence = frame.sequence; result.received_tick = frame.received_tick; result.received_utc = frame.received_utc;
        // Provenance stays in the original analyzed canvas, not crop coordinates.
        result.sources = frame.sources; result.source_count = frame.source_count;
        result.source_canvas_width = frame.source_canvas_width; result.source_canvas_height = frame.source_canvas_height;
        result.pixels.assign(static_cast<size_t>(stride * height), 0);
        for (long y = 0; y < height; ++y) {
            const long row = frame.bottom_up ? frame.height - 1 - roi.top - y : roi.top + y;
            std::copy_n(frame.pixels.data() + static_cast<size_t>(row) * frame.stride + static_cast<size_t>(roi.left) * 3,
                        static_cast<size_t>(width) * 3, result.pixels.data() + static_cast<size_t>(y) * result.stride);
        }
        output = std::move(result);
        return S_OK;
    } catch (const std::bad_alloc&) { return E_OUTOFMEMORY; }
}

bool selection_frame_rect(const RECT& display, POINT first, POINT last, long width, long height,
                          const RECT& limit, RECT& output) {
    const long dw = display.right - display.left, dh = display.bottom - display.top;
    if (dw <= 0 || dh <= 0 || width <= 0 || height <= 0 || !PtInRect(&display, first) ||
        limit.left < 0 || limit.top < 0 || limit.right > width || limit.bottom > height ||
        limit.right <= limit.left || limit.bottom <= limit.top) return false;
    auto floor_x = [&](long x) { return static_cast<long>(static_cast<long long>((std::clamp)(x,display.left,display.right)-display.left)*width/dw); };
    auto floor_y = [&](long y) { return static_cast<long>(static_cast<long long>((std::clamp)(y,display.top,display.bottom)-display.top)*height/dh); };
    if (!PtInRect(&limit, POINT{floor_x(first.x),floor_y(first.y)})) return false;
    auto ceil_x = [&](long x) { return static_cast<long>((static_cast<long long>((std::clamp)(x,display.left,display.right)-display.left)*width+dw-1)/dw); };
    auto ceil_y = [&](long y) { return static_cast<long>((static_cast<long long>((std::clamp)(y,display.top,display.bottom)-display.top)*height+dh-1)/dh); };
    RECT result{(std::max)(limit.left,floor_x((std::min)(first.x,last.x))),
                (std::max)(limit.top,floor_y((std::min)(first.y,last.y))),
                (std::min)(limit.right,ceil_x((std::max)(first.x,last.x))),
                (std::min)(limit.bottom,ceil_y((std::max)(first.y,last.y)))};
    if (result.right-result.left < 2 || result.bottom-result.top < 2) return false;
    output=result;
    return true;
}
}
