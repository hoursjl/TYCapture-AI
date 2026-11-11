#include "video_flip.h"

namespace tycapture {
HRESULT read_video_flip(IAMVideoControl* control, IPin* pin, long& capabilities, long& mode) {
    if (!control || !pin) return E_POINTER;
    long caps = 0, current = 0;
    HRESULT hr = control->GetCaps(pin, &caps);
    if (SUCCEEDED(hr)) hr = control->GetMode(pin, &current);
    if (SUCCEEDED(hr)) { capabilities = caps; mode = current; }
    return hr;
}

HRESULT set_video_flip(IAMVideoControl* control, IPin* pin, long flag, bool enabled, bool& attempted, const std::function<bool()>& current) {
    attempted = false;
    if (flag != VideoControlFlag_FlipHorizontal && flag != VideoControlFlag_FlipVertical) return E_INVALIDARG;
    long capabilities = 0, mode = 0;
    HRESULT hr = read_video_flip(control, pin, capabilities, mode);
    if (FAILED(hr)) return hr;
    if (!(capabilities & flag) || (mode & (VideoControlFlag_ExternalTriggerEnable | VideoControlFlag_Trigger))) return HRESULT_FROM_WIN32(ERROR_NOT_SUPPORTED);
    const long target = enabled ? mode | flag : mode & ~flag;
    if (target == mode) return S_OK;
    if (current && !current()) return HRESULT_FROM_WIN32(ERROR_REVISION_MISMATCH);
    attempted = true;
    hr = control->SetMode(pin, target);
    long actual = 0;
    if (SUCCEEDED(hr)) hr = control->GetMode(pin, &actual);
    if (SUCCEEDED(hr) && actual != target) return E_FAIL;
    return hr;
}
}
