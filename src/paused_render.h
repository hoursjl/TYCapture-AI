#pragma once

#include "preview.h"

namespace tycapture {
bool draw_paused_frame(HDC dc, const RECT& bounds, const RECT& target, const VideoFrame* frame, bool zoomed = false);
bool draw_paused_frame(HDC dc, const RECT& bounds, const RECT& target, const VideoFrame* frame, unsigned int zoom_percent,
                       double focus_x = 0.5, double focus_y = 0.5);
bool draw_paused_picture(HDC dc, const RECT& target, long video_width, long video_height, const OverlayImage& image, unsigned char opacity);
}
