#pragma once

#include <windows.h>
#include <dshow.h>
#include <functional>
#include <string>
#include <vector>

namespace tycapture {
struct AudioInput {
    std::wstring id;
    std::wstring name;
    bool enabled = false;
    HRESULT status = E_FAIL;
};
HRESULT list_audio_inputs(IBaseFilter* filter, std::vector<AudioInput>& inputs);
HRESULT set_mixer_enabled(IAMAudioInputMixer* mixer, bool expected, bool enabled, bool& attempted, const std::function<bool()>& current = {});
HRESULT set_audio_input(IBaseFilter* filter, const std::wstring& id, bool expected, bool enabled, bool& attempted, const std::function<bool()>& current = {});
}
