#include "avi_master.h"
#include <wrl/client.h>

namespace tycapture {
HRESULT set_avi_master(IBaseFilter* mux, AviMaster master) {
    if (!mux) return E_POINTER;
    if (master != AviMaster::None && master != AviMaster::Video && master != AviMaster::Audio) return E_INVALIDARG;
    Microsoft::WRL::ComPtr<IConfigAviMux> config;
    HRESULT hr = mux->QueryInterface(IID_PPV_ARGS(&config));
    if (FAILED(hr)) return hr;
    if (master == AviMaster::None) return config->SetMasterStream(-1);
    Microsoft::WRL::ComPtr<IEnumPins> pins;
    hr = mux->EnumPins(&pins);
    if (FAILED(hr)) return hr;
    LONG index = 0;
    bool found = false;
    LONG selected = -1;
    for (unsigned int count = 0; count < 1024; ++count) {
        Microsoft::WRL::ComPtr<IPin> pin;
        hr = pins->Next(1, &pin, nullptr);
        if (hr == S_FALSE) break;
        if (hr != S_OK || !pin) return FAILED(hr) ? hr : E_UNEXPECTED;
        PIN_DIRECTION direction{};
        hr = pin->QueryDirection(&direction);
        if (FAILED(hr)) return hr;
        if (direction != PINDIR_INPUT) continue;
        AM_MEDIA_TYPE type{};
        hr = pin->ConnectionMediaType(&type);
        if (hr == VFW_E_NOT_CONNECTED) continue;
        if (FAILED(hr)) return hr;
        const bool match = type.majortype == (master == AviMaster::Audio ? MEDIATYPE_Audio : MEDIATYPE_Video);
        if (type.pbFormat) CoTaskMemFree(type.pbFormat);
        if (type.pUnk) type.pUnk->Release();
        if (match) {
            if (found) return HRESULT_FROM_WIN32(ERROR_DUP_NAME);
            found = true;
            selected = index;
        }
        ++index;
    }
    if (hr != S_FALSE) return HRESULT_FROM_WIN32(ERROR_TOO_MANY_NAMES);
    if (!found) return VFW_E_NOT_FOUND;
    return config->SetMasterStream(selected);
}
}
