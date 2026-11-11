#pragma once

#include <windows.h>
#include <dshow.h>
#include <functional>

namespace tycapture {
HRESULT read_video_flip(IAMVideoControl* control, IPin* pin, long& capabilities, long& mode);
HRESULT set_video_flip(IAMVideoControl* control, IPin* pin, long flag, bool enabled, bool& attempted, const std::function<bool()>& current = {});
}
