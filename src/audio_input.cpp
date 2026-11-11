#include "audio_input.h"
#include <wrl/client.h>
#include <new>
#include <utility>

namespace tycapture {
using Microsoft::WRL::ComPtr;
namespace {
struct TaskString {
    LPWSTR value = nullptr;
    ~TaskString() { CoTaskMemFree(value); }
};
}

HRESULT list_audio_inputs(IBaseFilter* filter, std::vector<AudioInput>& inputs) {
    if (!filter) return E_POINTER;
    ComPtr<IEnumPins> enumerator;
    HRESULT hr = filter->EnumPins(&enumerator);
    if (FAILED(hr)) return hr;
    if (!enumerator) return E_UNEXPECTED;
    try {
        std::vector<AudioInput> found;
        for (unsigned int count = 0; count < 1024; ++count) {
            ComPtr<IPin> pin;
            hr = enumerator->Next(1, &pin, nullptr);
            if (hr == S_FALSE) { inputs = std::move(found); return S_OK; }
            if (hr != S_OK || !pin) return FAILED(hr) ? hr : E_UNEXPECTED;
            PIN_DIRECTION direction{};
            hr = pin->QueryDirection(&direction);
            if (FAILED(hr)) return hr;
            if (direction != PINDIR_INPUT) continue;
            ComPtr<IAMAudioInputMixer> mixer;
            hr = pin.As(&mixer);
            if (hr == E_NOINTERFACE) continue;
            if (FAILED(hr)) return hr;
            TaskString id;
            hr = pin->QueryId(&id.value);
            if (FAILED(hr)) return hr;
            if (!id.value || !*id.value || wcsnlen_s(id.value, 1025) > 1024) return HRESULT_FROM_WIN32(ERROR_INVALID_DATA);
            AudioInput item{}; item.id = id.value;
            for (const auto& prior : found) if (prior.id == item.id) return HRESULT_FROM_WIN32(ERROR_DUP_NAME);
            PIN_INFO info{};
            hr = pin->QueryPinInfo(&info);
            ComPtr<IBaseFilter> owner;
            owner.Attach(info.pFilter);
            if (SUCCEEDED(hr)) item.name.assign(info.achName, wcsnlen_s(info.achName, _countof(info.achName)));
            if (item.name.empty()) item.name = item.id;
            BOOL enabled = FALSE;
            item.status = mixer->get_Enable(&enabled);
            item.enabled = enabled != FALSE;
            found.push_back(std::move(item));
        }
    } catch (const std::bad_alloc&) { return E_OUTOFMEMORY; }
    return HRESULT_FROM_WIN32(ERROR_TOO_MANY_NAMES);
}

HRESULT set_mixer_enabled(IAMAudioInputMixer* mixer, bool expected, bool enabled, bool& attempted, const std::function<bool()>& current) {
    attempted = false;
    if (!mixer) return E_POINTER;
    BOOL actual = FALSE;
    HRESULT hr = mixer->get_Enable(&actual);
    if (FAILED(hr)) return hr;
    if ((actual != FALSE) != expected) return HRESULT_FROM_WIN32(ERROR_REVISION_MISMATCH);
    if (expected == enabled) return S_OK;
    if (current && !current()) return HRESULT_FROM_WIN32(ERROR_REVISION_MISMATCH);
    attempted = true;
    hr = mixer->put_Enable(enabled ? TRUE : FALSE);
    if (SUCCEEDED(hr)) hr = mixer->get_Enable(&actual);
    if (SUCCEEDED(hr) && (actual != FALSE) != enabled) return E_FAIL;
    return hr;
}

HRESULT set_audio_input(IBaseFilter* filter, const std::wstring& id, bool expected, bool enabled, bool& attempted, const std::function<bool()>& current) {
    attempted = false;
    if (!filter) return E_POINTER;
    if (id.empty() || id.find(L'\0') != std::wstring::npos) return E_INVALIDARG;
    ComPtr<IPin> pin;
    HRESULT hr = filter->FindPin(id.c_str(), &pin);
    if (SUCCEEDED(hr) && !pin) return E_UNEXPECTED;
    PIN_DIRECTION direction{};
    if (SUCCEEDED(hr)) hr = pin->QueryDirection(&direction);
    if (SUCCEEDED(hr) && direction != PINDIR_INPUT) hr = E_INVALIDARG;
    ComPtr<IAMAudioInputMixer> mixer;
    if (SUCCEEDED(hr)) hr = pin.As(&mixer);
    if (SUCCEEDED(hr)) hr = set_mixer_enabled(mixer.Get(), expected, enabled, attempted, current);
    return hr;
}
}
