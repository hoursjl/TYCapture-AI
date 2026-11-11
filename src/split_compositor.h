#pragma once

#include "preview.h"
#include <vector>

namespace tycapture {
HRESULT compose_split_frame(const std::vector<const VideoFrame*>& frames, unsigned int slots,
                            unsigned int width, unsigned int height, VideoFrame& output);
}
