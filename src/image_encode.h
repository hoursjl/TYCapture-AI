#pragma once

#include "preview.h"
#include <objidl.h>

namespace tycapture {

enum class ImageFormat { Bmp, Png, Jpeg };
HRESULT encode_image(const VideoFrame& frame, ImageFormat format, IStream* output);

}
