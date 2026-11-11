#pragma once
#include "frame_zoom.h"
#include "frame_mirror.h"
namespace tycapture {
// Apply per-camera effects before the composite is published.
inline HRESULT apply_split_source_effects(VideoFrame& frame, unsigned int percent, bool mirror,
                                          double focus_x = 0.5, double focus_y = 0.5) {
    HRESULT hr = zoom_frame(frame, percent, focus_x, focus_y);
    if (SUCCEEDED(hr) && mirror) hr = mirror_frame_horizontal(frame);
    return hr;
}
}
