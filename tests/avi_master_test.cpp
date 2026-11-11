#include "avi_master.h"
#include <cassert>
#include <wrl/client.h>

int main() {
    using Microsoft::WRL::ComPtr;
    assert(SUCCEEDED(CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED)));
    {
        ComPtr<IBaseFilter> mux;
        assert(SUCCEEDED(CoCreateInstance(CLSID_AviDest, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&mux))));
        assert(tycapture::set_avi_master(nullptr, tycapture::AviMaster::None) == E_POINTER);
        assert(tycapture::set_avi_master(mux.Get(), static_cast<tycapture::AviMaster>(99)) == E_INVALIDARG);
        assert(SUCCEEDED(tycapture::set_avi_master(mux.Get(), tycapture::AviMaster::None)));
        assert(tycapture::set_avi_master(mux.Get(), tycapture::AviMaster::Audio) == VFW_E_NOT_FOUND);
        assert(tycapture::set_avi_master(mux.Get(), tycapture::AviMaster::Video) == VFW_E_NOT_FOUND);
        ComPtr<IConfigAviMux> config;
        LONG master = 0;
        assert(SUCCEEDED(mux.As(&config)) && SUCCEEDED(config->GetMasterStream(&master)) && master == -1);
    }
    CoUninitialize();
}
