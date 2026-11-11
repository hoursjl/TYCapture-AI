#pragma once

#include "hevc_recorder.h"
#include "sample_grabber.h"
#include <atomic>

namespace tycapture {

class RecordingCallback final : public SampleGrabberCallback {
public:
    RecordingCallback(HevcRecorder& recorder, RecordingStream stream, const PcmAudioFormat* audio = nullptr)
        : recorder_(recorder), stream_(stream), audio_rate_(audio ? audio->samples_per_second : 0),
          audio_block_align_(audio ? audio->channels * (audio->bits_per_sample / 8) : 0) {}
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID iid, void** object) override;
    ULONG STDMETHODCALLTYPE AddRef() override;
    ULONG STDMETHODCALLTYPE Release() override;
    HRESULT STDMETHODCALLTYPE SampleCB(double time, IMediaSample* sample) override;
    HRESULT STDMETHODCALLTYPE BufferCB(double time, BYTE* buffer, long length) override;
    void configure_video_zoom(int width, int height, bool bottom_up, unsigned int percent,
                              double focus_x = 0.5, double focus_y = 0.5) {
        video_width_ = width; video_height_ = height; video_bottom_up_ = bottom_up;
        zoom_percent_.store(percent, std::memory_order_relaxed);
        focus_x_.store(focus_x, std::memory_order_relaxed);
        focus_y_.store(focus_y, std::memory_order_relaxed);
    }
    void set_video_zoom(unsigned int percent) { zoom_percent_.store(percent, std::memory_order_relaxed); }
    void set_video_zoom_focus(double focus_x, double focus_y) {
        focus_x_.store(focus_x, std::memory_order_relaxed);
        focus_y_.store(focus_y, std::memory_order_relaxed);
    }
    void set_video_mirror(bool enabled) { mirror_.store(enabled, std::memory_order_relaxed); }

private:
    volatile long references_ = 1;
    HevcRecorder& recorder_;
    RecordingStream stream_;
    unsigned int audio_rate_ = 0;
    unsigned int audio_block_align_ = 0;
    int video_width_ = 0;
    int video_height_ = 0;
    bool video_bottom_up_ = false;
    std::atomic<unsigned int> zoom_percent_{100};
    std::atomic<double> focus_x_{0.5};
    std::atomic<double> focus_y_{0.5};
    std::atomic<bool> mirror_{false};
};

}
