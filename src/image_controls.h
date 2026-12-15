#pragma once

#include "preview.h"
#include "preview_tone.h"

namespace tycapture {
HRESULT show_image_controls(HWND owner, Preview& preview);
using PreviewToneChanged = void (*)(HWND owner, PreviewTone tone);
HRESULT show_preview_tone(HWND owner, PreviewTone tone, PreviewToneChanged changed);
}
