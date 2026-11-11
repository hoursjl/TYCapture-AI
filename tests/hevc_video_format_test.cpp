#include "hevc_video_format.h"
#include <cassert>
#include <limits>

int main() {
    BITMAPINFOHEADER bitmap{};
    bitmap.biSize = sizeof(bitmap);
    bitmap.biWidth = 640;
    bitmap.biHeight = 480;
    bitmap.biPlanes = 1;
    bitmap.biBitCount = 24;
    bitmap.biCompression = BI_RGB;
    tycapture::HevcVideoFormat result{};
    assert(tycapture::describe_hevc_video(bitmap, result));
    assert(result.width == 640 && result.height == 480 && result.bottom_up);
    bitmap.biHeight = -480;
    assert(tycapture::describe_hevc_video(bitmap, result));
    assert(result.width == 640 && result.height == 480 && !result.bottom_up);
    bitmap.biHeight = (std::numeric_limits<LONG>::min)();
    assert(!tycapture::describe_hevc_video(bitmap, result));
    bitmap.biHeight = -479;
    assert(!tycapture::describe_hevc_video(bitmap, result));
    bitmap.biHeight = 480;
    bitmap.biCompression = BI_BITFIELDS;
    assert(!tycapture::describe_hevc_video(bitmap, result));
    bitmap.biCompression = BI_RGB;
    bitmap.biPlanes = 2;
    assert(!tycapture::describe_hevc_video(bitmap, result));
    bitmap.biPlanes = 1;
    bitmap.biBitCount = 32;
    assert(!tycapture::describe_hevc_video(bitmap, result));
}
