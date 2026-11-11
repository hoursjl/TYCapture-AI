#include "hevc_recorder.h"
#include "recording_queue_limits.h"
#include <mferror.h>
#include <future>
#include <new>
#include <system_error>

namespace tycapture {

HevcRecorder::~HevcRecorder() { if (worker_.joinable()) stop(); }

void HevcRecorder::fail(HRESULT error) {
    HRESULT expected = S_OK;
    status_.compare_exchange_strong(expected, error);
    accepting_ = false;
    queue_.close();
}

HRESULT HevcRecorder::start(const std::wstring& path, int width, int height, std::int64_t interval, unsigned int bitrate, const PcmAudioFormat* audio, bool bottom_up) {
    if (started_) return MF_E_INVALIDREQUEST;
    started_ = true;
    RecordingQueueLimits limits{};
    if (!recording_queue_limits(width, height, interval, limits) || !queue_.set_limits(limits.max_samples, limits.max_bytes)) {
        fail(E_INVALIDARG);
        return E_INVALIDARG;
    }
    const bool has_audio = audio != nullptr;
    const PcmAudioFormat format = audio ? *audio : PcmAudioFormat{};
    std::promise<HRESULT> startup;
    auto result = startup.get_future();
    try {
        worker_ = std::thread([this, path, width, height, interval, bitrate, has_audio, format, bottom_up, startup = std::move(startup)]() mutable {
            const HRESULT initialized = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
            if (FAILED(initialized)) { fail(initialized); startup.set_value(initialized); return; }
            {
                HevcWriter writer;
                const HRESULT opened = writer.open(path, width, height, interval, bitrate, has_audio ? &format : nullptr, bottom_up);
                if (FAILED(opened)) { fail(opened); startup.set_value(opened); }
                else {
                    accepting_ = true;
                    startup.set_value(S_OK);
                    RecordingSample sample;
                    while (queue_.pop(sample)) {
                        HRESULT hr = S_OK;
                        if (sample.stream == RecordingStream::Video) hr = writer.write_video(sample.data.data(), sample.data.size(), sample.timestamp);
                        else if (sample.stream == RecordingStream::Audio && has_audio) {
                            const auto bytes_per_second = static_cast<std::uint64_t>(format.samples_per_second) * format.channels * (format.bits_per_sample / 8);
                            const auto duration = static_cast<std::int64_t>(sample.data.size() * std::uint64_t{10000000} / bytes_per_second);
                            hr = writer.write_audio(sample.data.data(), sample.data.size(), sample.timestamp, duration);
                        } else hr = E_INVALIDARG;
                        if (FAILED(hr)) { fail(hr); break; }
                    }
                    const HRESULT finished = writer.finish();
                    if (FAILED(finished)) fail(finished);
                }
            }
            CoUninitialize();
        });
    } catch (const std::system_error&) { return E_OUTOFMEMORY; }
      catch (const std::bad_alloc&) { return E_OUTOFMEMORY; }
    const HRESULT opened = result.get();
    if (FAILED(opened)) worker_.join();
    return opened;
}

HRESULT HevcRecorder::submit(RecordingStream stream, std::int64_t timestamp, const unsigned char* data, std::size_t size) {
    if (!accepting_) return MF_E_INVALIDREQUEST;
    const auto result = queue_.push(stream, timestamp, data, size);
    if (result == QueueResult::Accepted) return S_OK;
    if (result == QueueResult::Closed) return MF_E_INVALIDREQUEST;
    if (result == QueueResult::Invalid) return E_INVALIDARG;
    const HRESULT hr = result == QueueResult::Full ? HRESULT_FROM_WIN32(ERROR_INSUFFICIENT_BUFFER) : E_OUTOFMEMORY;
    fail(hr);
    return hr;
}

HRESULT HevcRecorder::stop() {
    if (!worker_.joinable()) return MF_E_INVALIDREQUEST;
    accepting_ = false;
    queue_.close();
    worker_.join();
    return status_;
}

}
