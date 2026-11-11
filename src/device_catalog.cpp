#include "device_catalog.h"

#include <windows.h>
#include <dshow.h>
#include <wrl/client.h>
#include <stdexcept>

using Microsoft::WRL::ComPtr;

namespace tycapture {

static std::vector<VideoDevice> enumerate_devices(REFCLSID category) {
    const HRESULT init = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    if (FAILED(init) && init != RPC_E_CHANGED_MODE) {
        throw std::runtime_error("COM initialization failed");
    }
    struct ComScope {
        bool initialized;
        ~ComScope() { if (initialized) CoUninitialize(); }
    } scope{SUCCEEDED(init)};

    ComPtr<ICreateDevEnum> enumerator;
    HRESULT hr = CoCreateInstance(CLSID_SystemDeviceEnum, nullptr, CLSCTX_INPROC_SERVER,
                                  IID_PPV_ARGS(&enumerator));
    if (FAILED(hr)) throw std::runtime_error("Device enumerator creation failed");

    ComPtr<IEnumMoniker> items;
    hr = enumerator->CreateClassEnumerator(category, &items, 0);
    if (hr == S_FALSE) return {};
    if (FAILED(hr)) throw std::runtime_error("Device enumeration failed");

    std::vector<VideoDevice> devices;
    ComPtr<IMoniker> moniker;
    while (items->Next(1, &moniker, nullptr) == S_OK) {
        ComPtr<IPropertyBag> properties;
        LPOLESTR display_name = nullptr;
        VARIANT name;
        VariantInit(&name);
        hr = moniker->BindToStorage(nullptr, nullptr, IID_PPV_ARGS(&properties));
        if (SUCCEEDED(hr)) hr = properties->Read(L"FriendlyName", &name, nullptr);
        const HRESULT id_hr = moniker->GetDisplayName(nullptr, nullptr, &display_name);
        if (SUCCEEDED(hr) && name.vt == VT_BSTR && name.bstrVal &&
            *name.bstrVal && SUCCEEDED(id_hr) && display_name && *display_name) {
            devices.push_back({display_name, name.bstrVal});
        }
        CoTaskMemFree(display_name);
        VariantClear(&name);
        moniker.Reset();
    }
    return devices;
}

std::vector<VideoDevice> enumerate_video_devices() { return enumerate_devices(CLSID_VideoInputDeviceCategory); }
std::vector<VideoDevice> enumerate_audio_devices() { return enumerate_devices(CLSID_AudioInputDeviceCategory); }
std::vector<VideoDevice> enumerate_video_compressors() { return enumerate_devices(CLSID_VideoCompressorCategory); }
std::vector<VideoDevice> enumerate_audio_compressors() { return enumerate_devices(CLSID_AudioCompressorCategory); }

}
