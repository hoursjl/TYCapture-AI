#include "still_trigger.h"

namespace tycapture {
HRESULT trigger_still(IAMVideoControl* control, IPin* pin) {
    if (!control || !pin) return E_POINTER;
    long capabilities = 0;
    HRESULT hr = control->GetCaps(pin, &capabilities);
    if (FAILED(hr)) return hr;
    if (!(capabilities & VideoControlFlag_Trigger)) return HRESULT_FROM_WIN32(ERROR_NOT_SUPPORTED);
    long mode = 0;
    hr = control->GetMode(pin, &mode);
    if (FAILED(hr)) return hr;
    return control->SetMode(pin, mode | VideoControlFlag_Trigger);
}

HRESULT enable_external_still(IAMVideoControl* control, IPin* pin, bool& changed, long& original) {
    changed = false;
    if (!control || !pin) return E_POINTER;
    long caps = 0, mode = 0;
    HRESULT hr = control->GetCaps(pin, &caps);
    if (FAILED(hr)) return hr;
    if (!(caps & VideoControlFlag_ExternalTriggerEnable)) return HRESULT_FROM_WIN32(ERROR_NOT_SUPPORTED);
    hr = control->GetMode(pin, &mode);
    if (FAILED(hr)) return hr;
    original = mode & ~VideoControlFlag_Trigger;
    if (original & VideoControlFlag_ExternalTriggerEnable) return S_OK;
    changed = true;
    return control->SetMode(pin, original | VideoControlFlag_ExternalTriggerEnable);
}

HRESULT restore_external_still(IAMVideoControl* control, IPin* pin, bool changed, long original) {
    if (!control || !pin) return E_POINTER;
    if (!changed) return S_OK;
    long mode = 0;
    const HRESULT hr = control->GetMode(pin, &mode);
    if (FAILED(hr)) return hr;
    if ((mode & ~VideoControlFlag_Trigger) != (original | VideoControlFlag_ExternalTriggerEnable))
        return HRESULT_FROM_WIN32(ERROR_REVISION_MISMATCH);
    return control->SetMode(pin, original);
}
}
