#include "still_trigger.h"
#include <cassert>

class FakeVideoControl final : public IAMVideoControl {
public:
    long caps = VideoControlFlag_Trigger;
    long mode = VideoControlFlag_ExternalTriggerEnable;
    long written = 0;
    int writes = 0;
    HRESULT caps_result = S_OK, mode_result = S_OK, set_result = S_OK;
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID, void**) override { return E_NOINTERFACE; }
    ULONG STDMETHODCALLTYPE AddRef() override { return 1; }
    ULONG STDMETHODCALLTYPE Release() override { return 1; }
    HRESULT STDMETHODCALLTYPE GetCaps(IPin*, long* result) override { *result = caps; return caps_result; }
    HRESULT STDMETHODCALLTYPE SetMode(IPin*, long value) override { written = value; ++writes; if (SUCCEEDED(set_result)) mode = value; return set_result; }
    HRESULT STDMETHODCALLTYPE GetMode(IPin*, long* result) override { *result = mode; return mode_result; }
    HRESULT STDMETHODCALLTYPE GetCurrentActualFrameRate(IPin*, LONGLONG*) override { return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE GetMaxAvailableFrameRate(IPin*, long, SIZE, LONGLONG*) override { return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE GetFrameRateList(IPin*, long, SIZE, long*, LONGLONG**) override { return E_NOTIMPL; }
};

int main() {
    FakeVideoControl control;
    IPin* pin = reinterpret_cast<IPin*>(1);
    assert(tycapture::trigger_still(nullptr, pin) == E_POINTER);
    assert(tycapture::trigger_still(&control, nullptr) == E_POINTER);
    assert(tycapture::trigger_still(&control, pin) == S_OK);
    assert(control.writes == 1 && control.written == (VideoControlFlag_ExternalTriggerEnable | VideoControlFlag_Trigger));
    control.caps = 0;
    assert(tycapture::trigger_still(&control, pin) == HRESULT_FROM_WIN32(ERROR_NOT_SUPPORTED) && control.writes == 1);
    control.caps = VideoControlFlag_Trigger;
    control.mode_result = E_FAIL;
    assert(tycapture::trigger_still(&control, pin) == E_FAIL && control.writes == 1);
    control.mode_result = S_OK;
    control.set_result = E_ACCESSDENIED;
    assert(tycapture::trigger_still(&control, pin) == E_ACCESSDENIED && control.writes == 2);
    control.set_result = S_OK;
    control.caps = VideoControlFlag_ExternalTriggerEnable | VideoControlFlag_Trigger;
    control.mode = VideoControlFlag_FlipHorizontal | VideoControlFlag_Trigger;
    bool changed = false; long original = -1;
    assert(tycapture::enable_external_still(&control, pin, changed, original) == S_OK && changed);
    assert(original == VideoControlFlag_FlipHorizontal);
    assert(control.written == (VideoControlFlag_FlipHorizontal | VideoControlFlag_ExternalTriggerEnable));
    assert(tycapture::restore_external_still(&control, pin, changed, original) == S_OK && control.written == VideoControlFlag_FlipHorizontal);
    control.mode = VideoControlFlag_ExternalTriggerEnable | VideoControlFlag_Trigger;
    const int writes = control.writes;
    assert(tycapture::enable_external_still(&control, pin, changed, original) == S_OK && !changed && control.writes == writes);
    assert(tycapture::restore_external_still(&control, pin, changed, original) == S_OK && control.writes == writes);
    control.caps = 0;
    assert(tycapture::enable_external_still(&control, pin, changed, original) == HRESULT_FROM_WIN32(ERROR_NOT_SUPPORTED) && !changed);
    control.caps = VideoControlFlag_ExternalTriggerEnable;
    control.mode = 0;
    control.set_result = E_ACCESSDENIED;
    assert(tycapture::enable_external_still(&control, pin, changed, original) == E_ACCESSDENIED && changed);
    control.set_result = S_OK;
    control.mode = VideoControlFlag_FlipVertical | VideoControlFlag_ExternalTriggerEnable;
    const int before_restore = control.writes;
    assert(tycapture::restore_external_still(&control, pin, true, 0) == HRESULT_FROM_WIN32(ERROR_REVISION_MISMATCH) && control.writes == before_restore);
}
