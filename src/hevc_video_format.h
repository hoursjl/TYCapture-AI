#pragma once
#include <windows.h>

namespace tycapture {
struct HevcVideoFormat {
    int width = 0;
    int height = 0;
    bool bottom_up = true;
};
bool describe_hevc_video(const BITMAPINFOHEADER& bitmap, HevcVideoFormat& result);
}
