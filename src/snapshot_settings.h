#pragma once

#include "image_encode.h"
#include <string>

namespace tycapture {
HRESULT save_snapshot_settings(HKEY key, const std::wstring& path, ImageFormat format);
HRESULT load_snapshot_settings(HKEY key, std::wstring& path, ImageFormat& format);
}
