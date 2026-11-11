#pragma once

#include <windows.h>

namespace tycapture {

RECT fit_video_rect(int width, int height, long video_width, long video_height, bool preserve_aspect);
bool native_preview_client_size(long video_width, long video_height, int max_width, int max_height, int min_width, int fixed_height, SIZE& result);

}
