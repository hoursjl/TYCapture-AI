#pragma once
#include <windows.h>
#include <objidl.h>
#include <string>
#include <vector>

namespace tycapture {
struct OverlayImage {
    unsigned int width = 0;
    unsigned int height = 0;
    std::vector<unsigned char> bgra;
};
HRESULT decode_overlay_image(IStream* stream, OverlayImage& result);
HRESULT load_overlay_image(const std::wstring& path, OverlayImage& result);
}
