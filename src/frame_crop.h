#pragma once
#include "preview.h"

namespace tycapture {
// Crop already processed pixels; bounds use top-left, half-open coordinates.
HRESULT crop_frame(const VideoFrame& frame, const RECT& roi, VideoFrame& output);
bool selection_frame_rect(const RECT& display, POINT first, POINT last, long width, long height,
                          const RECT& limit, RECT& output);
}
