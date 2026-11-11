#include "hevc_video_format.h"
#include <limits>

namespace tycapture {
bool describe_hevc_video(const BITMAPINFOHEADER& bitmap, HevcVideoFormat& result) {
    if (bitmap.biSize < sizeof(BITMAPINFOHEADER) || bitmap.biPlanes != 1 || bitmap.biBitCount != 24 ||
        bitmap.biCompression != BI_RGB || bitmap.biWidth <= 0 || bitmap.biWidth > 8192 ||
        bitmap.biHeight == 0 || bitmap.biHeight == (std::numeric_limits<LONG>::min)()) return false;
    const LONG height = bitmap.biHeight < 0 ? -bitmap.biHeight : bitmap.biHeight;
    if (height > 8192 || (bitmap.biWidth & 1) || (height & 1)) return false;
    result = {bitmap.biWidth, height, bitmap.biHeight > 0};
    return true;
}
}
