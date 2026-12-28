#pragma once

#include "preview.h"
#include "preview_tone.h"

namespace tycapture {
class AutoTuneSession;
using PreviewToneChanged = void (*)(HWND owner, PreviewTone tone);
HRESULT show_image_controls(HWND owner, Preview* preview, PreviewTone tone, PreviewToneChanged changed, AutoTuneSession& tune);
HRESULT show_preview_tone(HWND owner, PreviewTone tone, PreviewToneChanged changed);
}
