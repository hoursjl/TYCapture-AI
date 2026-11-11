#pragma once

#include "preview.h"
#include <vector>

namespace tycapture {
RECT split_image_rect(unsigned int width, unsigned int height, unsigned int slots,
                      unsigned int slot, long source_width, long source_height);
HRESULT compose_split_frame(const std::vector<const VideoFrame*>& frames, unsigned int slots,
                            unsigned int width, unsigned int height, VideoFrame& output);
}
