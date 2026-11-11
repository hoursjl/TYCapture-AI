#include "video_flip.h"
#include <cassert>

class FakeVideoControl : public IAMVideoControl {
public:
    long caps = VideoControlFlag_FlipHorizontal | VideoControlFlag_FlipVertical;
    long mode = 0;
    int writes = 0;
    bool ignore = false;
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID, void**) override { return E_NOINTERFACE; }
    ULONG STDMETHODCALLTYPE AddRef() override { return 1; }
    ULONG STDMETHODCALLTYPE Release() override { return 1; }
    HRESULT STDMETHODCALLTYPE GetCaps(IPin*, long* value) override { *value = caps; return S_OK; }
    HRESULT STDMETHODCALLTYPE SetMode(IPin*, long value) override { ++writes; if (!ignore) mode = value; return S_OK; }
    HRESULT STDMETHODCALLTYPE GetMode(IPin*, long* value) override { *value = mode; return S_OK; }
    HRESULT STDMETHODCALLTYPE GetCurrentActualFrameRate(IPin*, LONGLONG*) override { return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE GetMaxAvailableFrameRate(IPin*, long, SIZE, LONGLONG*) override { return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE GetFrameRateList(IPin*, long, SIZE, long*, LONGLONG**) override { return E_NOTIMPL; }
};

int main() {
    FakeVideoControl control;
    auto* pin = reinterpret_cast<IPin*>(1);
    long caps = 0, mode = 0;
    assert(SUCCEEDED(tycapture::read_video_flip(&control, pin, caps, mode)) && caps == 3 && mode == 0);
    bool attempted = false;
    assert(SUCCEEDED(tycapture::set_video_flip(&control, pin, VideoControlFlag_FlipHorizontal, true, attempted)) && attempted && control.mode == 1);
    assert(SUCCEEDED(tycapture::set_video_flip(&control, pin, VideoControlFlag_FlipVertical, true, attempted)) && attempted && control.mode == 3);
    assert(SUCCEEDED(tycapture::set_video_flip(&control, pin, VideoControlFlag_FlipHorizontal, true, attempted)) && !attempted && control.writes == 2);
    control.mode = VideoControlFlag_ExternalTriggerEnable;
    assert(FAILED(tycapture::set_video_flip(&control, pin, VideoControlFlag_FlipHorizontal, true, attempted)) && !attempted && control.writes == 2);
    control.mode = 0; control.caps = VideoControlFlag_FlipVertical;
    assert(FAILED(tycapture::set_video_flip(&control, pin, VideoControlFlag_FlipHorizontal, true, attempted)) && !attempted && control.writes == 2);
    assert(tycapture::set_video_flip(&control, pin, VideoControlFlag_FlipVertical, true, attempted, [] { return false; }) == HRESULT_FROM_WIN32(ERROR_REVISION_MISMATCH));
    assert(!attempted && control.writes == 2);
    control.ignore = true;
    assert(FAILED(tycapture::set_video_flip(&control, pin, VideoControlFlag_FlipVertical, true, attempted)) && attempted && control.writes == 3);
    assert(tycapture::set_video_flip(&control, pin, VideoControlFlag_Trigger, true, attempted) == E_INVALIDARG);
    assert(tycapture::read_video_flip(nullptr, pin, caps, mode) == E_POINTER);
}
