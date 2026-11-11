#pragma once

#include "image_encode.h"
#include <string>

namespace tycapture {
HRESULT save_numbered_snapshot(const VideoFrame& frame, ImageFormat format, const std::wstring& base_path, std::wstring& saved_path);
}
