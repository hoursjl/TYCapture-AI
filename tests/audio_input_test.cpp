#include "audio_input.h"
#include <cassert>

class FakeMixer : public IAMAudioInputMixer {
public:
    BOOL enabled = TRUE;
    bool ignore = false;
    int writes = 0;
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID, void**) override { return E_NOINTERFACE; }
    ULONG STDMETHODCALLTYPE AddRef() override { return 1; }
    ULONG STDMETHODCALLTYPE Release() override { return 1; }
    HRESULT STDMETHODCALLTYPE put_Enable(BOOL value) override { ++writes; if (!ignore) enabled = value; return S_OK; }
    HRESULT STDMETHODCALLTYPE get_Enable(BOOL* value) override { *value = enabled; return S_OK; }
    HRESULT STDMETHODCALLTYPE put_Mono(BOOL) override { return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE get_Mono(BOOL*) override { return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE put_MixLevel(double) override { return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE get_MixLevel(double*) override { return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE put_Pan(double) override { return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE get_Pan(double*) override { return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE put_Loudness(BOOL) override { return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE get_Loudness(BOOL*) override { return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE put_Treble(double) override { return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE get_Treble(double*) override { return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE get_TrebleRange(double*) override { return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE put_Bass(double) override { return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE get_Bass(double*) override { return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE get_BassRange(double*) override { return E_NOTIMPL; }
};

int main() {
    FakeMixer mixer;
    bool attempted = true;
    assert(SUCCEEDED(tycapture::set_mixer_enabled(&mixer, true, false, attempted)) && attempted && !mixer.enabled && mixer.writes == 1);
    assert(SUCCEEDED(tycapture::set_mixer_enabled(&mixer, false, false, attempted)) && !attempted && mixer.writes == 1);
    assert(tycapture::set_mixer_enabled(&mixer, true, true, attempted) == HRESULT_FROM_WIN32(ERROR_REVISION_MISMATCH) && !attempted);
    assert(tycapture::set_mixer_enabled(&mixer, false, true, attempted, [] { return false; }) == HRESULT_FROM_WIN32(ERROR_REVISION_MISMATCH) && !attempted);
    mixer.ignore = true;
    assert(FAILED(tycapture::set_mixer_enabled(&mixer, false, true, attempted)) && attempted && mixer.writes == 2);
    assert(tycapture::set_mixer_enabled(nullptr, false, true, attempted) == E_POINTER && !attempted);
}
