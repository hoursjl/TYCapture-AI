#pragma once

#include "hevc_audio_format.h"
#include "sample_grabber.h"
#include "split_hevc_recording.h"
#include <dshow.h>
#include <wrl/client.h>
#include <string>
#include <cstdint>

namespace tycapture {
class SplitAudioCapture {
public:
    ~SplitAudioCapture();
    HRESULT prepare(const std::wstring& device_id);
    HRESULT start(SplitHevcRecording& recorder, std::uint64_t session, std::int64_t origin);
    void stop();
    const PcmAudioFormat& format() const { return format_; }
    bool prepared() const { return graph_ != nullptr; }
private:
    Microsoft::WRL::ComPtr<IGraphBuilder> graph_;
    Microsoft::WRL::ComPtr<IMediaControl> control_;
    Microsoft::WRL::ComPtr<SampleGrabber> grabber_;
    Microsoft::WRL::ComPtr<IBaseFilter> grabber_filter_;
    Microsoft::WRL::ComPtr<IBaseFilter> sink_;
    SampleGrabberCallback* callback_ = nullptr;
    PcmAudioFormat format_{};
};
}
