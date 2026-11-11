#include "video_layout.h"
#include <algorithm>

namespace tycapture {

RECT fit_video_rect(int width, int height, long video_width, long video_height, bool preserve_aspect) {
    if (width <= 0 || height <= 0) return {};
    int fitted_width = width, fitted_height = height;
    if (preserve_aspect && video_width > 0 && video_height > 0) {
        if (static_cast<long long>(width) * video_height > static_cast<long long>(height) * video_width)
            fitted_width = (std::max)(1, static_cast<int>(static_cast<long long>(height) * video_width / video_height));
        else
            fitted_height = (std::max)(1, static_cast<int>(static_cast<long long>(width) * video_height / video_width));
    }
    const int left = (width - fitted_width) / 2, top = (height - fitted_height) / 2;
    return {left, top, left + fitted_width, top + fitted_height};
}

bool native_preview_client_size(long video_width, long video_height, int max_width, int max_height, int min_width, int fixed_height, SIZE& result) {
    if (video_width <= 0 || video_height <= 0 || min_width <= 0 || max_width < min_width || fixed_height < 0 || max_height <= fixed_height) return false;
    const int available_height = max_height - fixed_height;
    long width = video_width, height = video_height;
    if (width > max_width || height > available_height) {
        if (static_cast<long long>(max_width) * video_height <= static_cast<long long>(available_height) * video_width) {
            width = max_width;
            height = (std::max)(1L, static_cast<long>(static_cast<long long>(video_height) * width / video_width));
        } else {
            height = available_height;
            width = (std::max)(1L, static_cast<long>(static_cast<long long>(video_width) * height / video_height));
        }
    }
    result = {(std::max)(static_cast<long>(min_width), width), height + fixed_height};
    return true;
}

}
