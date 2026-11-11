#pragma once

#include "preview.h"

namespace tycapture {
HRESULT make_clipboard_dib(const VideoFrame& frame, HGLOBAL* output);
HRESULT copy_frame_to_clipboard(HWND owner, const VideoFrame& frame);
}
