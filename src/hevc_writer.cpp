#include "hevc_writer.h"
#include <mfapi.h>
#include <mferror.h>
#include <limits>
#include <cstring>

using Microsoft::WRL::ComPtr;

namespace tycapture {

HevcWriter::~HevcWriter() { if (started_) finish(); }

HRESULT HevcWriter::open(const std::wstring& path, int width, int height, std::int64_t interval, unsigned int bitrate, const PcmAudioFormat* audio, bool bottom_up) {
    if (started_) return MF_E_INVALIDREQUEST;
    if (path.empty() || width <= 0 || height <= 0 || width > 8192 || height > 8192 ||
        (width & 1) || (height & 1) || interval <= 0 || interval > (std::numeric_limits<UINT32>::max)() || bitrate == 0) return E_INVALIDARG;
    if (audio && (audio->samples_per_second < 8000 || audio->samples_per_second > 192000 ||
        audio->channels == 0 || audio->channels > 2 || audio->bits_per_sample != 16)) return E_INVALIDARG;
    const auto stride = (static_cast<std::uint64_t>(width) * 3 + 3) & ~std::uint64_t{3};
    const auto size = stride * static_cast<std::uint64_t>(height);
    if (size > (std::numeric_limits<DWORD>::max)()) return E_INVALIDARG;
    // Keep the created file from being replaced while the sink opens and writes it.
    file_guard_ = CreateFileW(path.c_str(), DELETE | FILE_READ_ATTRIBUTES, FILE_SHARE_READ | FILE_SHARE_WRITE,
                              nullptr, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file_guard_ == INVALID_HANDLE_VALUE) return HRESULT_FROM_WIN32(GetLastError());
    HRESULT hr = MFStartup(MF_VERSION);
    const bool mf_started = SUCCEEDED(hr);
    ComPtr<IMFAttributes> attrs;
    ComPtr<IMFMediaType> output, input;
    if (SUCCEEDED(hr)) hr = MFCreateAttributes(&attrs, 1);
    if (SUCCEEDED(hr)) hr = attrs->SetUINT32(MF_READWRITE_ENABLE_HARDWARE_TRANSFORMS, TRUE);
    if (SUCCEEDED(hr)) hr = MFCreateSinkWriterFromURL(path.c_str(), nullptr, attrs.Get(), &writer_);
    if (SUCCEEDED(hr)) hr = MFCreateMediaType(&output);
    if (SUCCEEDED(hr)) hr = output->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Video);
    if (SUCCEEDED(hr)) hr = output->SetGUID(MF_MT_SUBTYPE, MFVideoFormat_HEVC);
    if (SUCCEEDED(hr)) hr = output->SetUINT32(MF_MT_AVG_BITRATE, bitrate);
    if (SUCCEEDED(hr)) hr = output->SetUINT32(MF_MT_INTERLACE_MODE, MFVideoInterlace_Progressive);
    if (SUCCEEDED(hr)) hr = MFSetAttributeSize(output.Get(), MF_MT_FRAME_SIZE, width, height);
    if (SUCCEEDED(hr)) hr = MFSetAttributeRatio(output.Get(), MF_MT_FRAME_RATE, 10000000, static_cast<UINT32>(interval));
    if (SUCCEEDED(hr)) hr = MFSetAttributeRatio(output.Get(), MF_MT_PIXEL_ASPECT_RATIO, 1, 1);
    if (SUCCEEDED(hr)) hr = writer_->AddStream(output.Get(), &stream_);
    if (SUCCEEDED(hr)) hr = MFCreateMediaType(&input);
    if (SUCCEEDED(hr)) hr = input->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Video);
    if (SUCCEEDED(hr)) hr = input->SetGUID(MF_MT_SUBTYPE, MFVideoFormat_RGB24);
    if (SUCCEEDED(hr)) hr = input->SetUINT32(MF_MT_INTERLACE_MODE, MFVideoInterlace_Progressive);
    if (SUCCEEDED(hr)) hr = MFSetAttributeSize(input.Get(), MF_MT_FRAME_SIZE, width, height);
    if (SUCCEEDED(hr)) hr = MFSetAttributeRatio(input.Get(), MF_MT_FRAME_RATE, 10000000, static_cast<UINT32>(interval));
    if (SUCCEEDED(hr)) hr = MFSetAttributeRatio(input.Get(), MF_MT_PIXEL_ASPECT_RATIO, 1, 1);
    if (SUCCEEDED(hr)) hr = writer_->SetInputMediaType(stream_, input.Get(), nullptr);
    ComPtr<IMFMediaType> audio_output, audio_input;
    if (SUCCEEDED(hr) && audio) hr = MFCreateMediaType(&audio_output);
    if (SUCCEEDED(hr) && audio) hr = audio_output->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Audio);
    if (SUCCEEDED(hr) && audio) hr = audio_output->SetGUID(MF_MT_SUBTYPE, MFAudioFormat_AAC);
    if (SUCCEEDED(hr) && audio) hr = audio_output->SetUINT32(MF_MT_AUDIO_NUM_CHANNELS, audio->channels);
    if (SUCCEEDED(hr) && audio) hr = audio_output->SetUINT32(MF_MT_AUDIO_SAMPLES_PER_SECOND, audio->samples_per_second);
    if (SUCCEEDED(hr) && audio) hr = audio_output->SetUINT32(MF_MT_AUDIO_BITS_PER_SAMPLE, 16);
    if (SUCCEEDED(hr) && audio) hr = audio_output->SetUINT32(MF_MT_AUDIO_AVG_BYTES_PER_SECOND, 24000);
    if (SUCCEEDED(hr) && audio) hr = writer_->AddStream(audio_output.Get(), &audio_stream_);
    if (SUCCEEDED(hr) && audio) hr = MFCreateMediaType(&audio_input);
    if (SUCCEEDED(hr) && audio) hr = audio_input->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Audio);
    if (SUCCEEDED(hr) && audio) hr = audio_input->SetGUID(MF_MT_SUBTYPE, MFAudioFormat_PCM);
    if (SUCCEEDED(hr) && audio) hr = audio_input->SetUINT32(MF_MT_AUDIO_NUM_CHANNELS, audio->channels);
    if (SUCCEEDED(hr) && audio) hr = audio_input->SetUINT32(MF_MT_AUDIO_SAMPLES_PER_SECOND, audio->samples_per_second);
    if (SUCCEEDED(hr) && audio) hr = audio_input->SetUINT32(MF_MT_AUDIO_BITS_PER_SAMPLE, audio->bits_per_sample);
    if (SUCCEEDED(hr) && audio) hr = audio_input->SetUINT32(MF_MT_AUDIO_BLOCK_ALIGNMENT, audio->channels * 2);
    if (SUCCEEDED(hr) && audio) hr = audio_input->SetUINT32(MF_MT_AUDIO_AVG_BYTES_PER_SECOND, audio->samples_per_second * audio->channels * 2);
    if (SUCCEEDED(hr) && audio) hr = writer_->SetInputMediaType(audio_stream_, audio_input.Get(), nullptr);
    if (SUCCEEDED(hr)) hr = writer_->BeginWriting();
    if (FAILED(hr)) {
        writer_.Reset(); audio_input.Reset(); audio_output.Reset(); input.Reset(); output.Reset(); attrs.Reset();
        if (mf_started) MFShutdown();
        FILE_DISPOSITION_INFO disposition{TRUE};
        SetFileInformationByHandle(file_guard_, FileDispositionInfo, &disposition, sizeof(disposition));
        CloseHandle(file_guard_);
        file_guard_ = INVALID_HANDLE_VALUE;
        return hr;
    }
    frame_size_ = static_cast<DWORD>(size);
    stride_ = static_cast<DWORD>(stride);
    height_ = static_cast<unsigned int>(height);
    bottom_up_ = bottom_up;
    interval_ = interval;
    last_timestamp_ = -1;
    last_audio_timestamp_ = -1;
    audio_block_align_ = audio ? audio->channels * 2 : 0;
    started_ = true;
    return S_OK;
}

HRESULT HevcWriter::write_video(const unsigned char* data, std::size_t size, std::int64_t timestamp) {
    if (!started_) return MF_E_INVALIDREQUEST;
    if (!data || size != frame_size_ || timestamp < 0 || timestamp <= last_timestamp_) return E_INVALIDARG;
    ComPtr<IMFSample> sample;
    ComPtr<IMFMediaBuffer> buffer;
    HRESULT hr = MFCreateSample(&sample);
    if (SUCCEEDED(hr)) hr = MFCreateMemoryBuffer(frame_size_, &buffer);
    BYTE* target = nullptr;
    if (SUCCEEDED(hr)) hr = buffer->Lock(&target, nullptr, nullptr);
    if (SUCCEEDED(hr)) {
        if (bottom_up_) std::memcpy(target, data, frame_size_);
        else for (unsigned int row = 0; row < height_; ++row)
            std::memcpy(target + static_cast<std::size_t>(row) * stride_, data + static_cast<std::size_t>(height_ - row - 1) * stride_, stride_);
        hr = buffer->Unlock();
    }
    if (SUCCEEDED(hr)) hr = buffer->SetCurrentLength(frame_size_);
    if (SUCCEEDED(hr)) hr = sample->AddBuffer(buffer.Get());
    if (SUCCEEDED(hr)) hr = sample->SetSampleTime(timestamp);
    if (SUCCEEDED(hr)) hr = sample->SetSampleDuration(interval_);
    if (SUCCEEDED(hr)) hr = writer_->WriteSample(stream_, sample.Get());
    if (SUCCEEDED(hr)) last_timestamp_ = timestamp;
    return hr;
}

HRESULT HevcWriter::write_audio(const unsigned char* data, std::size_t size, std::int64_t timestamp, std::int64_t duration) {
    if (!started_ || !audio_block_align_) return MF_E_INVALIDREQUEST;
    if (!data || size == 0 || size > (std::numeric_limits<DWORD>::max)() || size % audio_block_align_ ||
        timestamp < 0 || timestamp <= last_audio_timestamp_ || duration <= 0) return E_INVALIDARG;
    ComPtr<IMFSample> sample;
    ComPtr<IMFMediaBuffer> buffer;
    HRESULT hr = MFCreateSample(&sample);
    if (SUCCEEDED(hr)) hr = MFCreateMemoryBuffer(static_cast<DWORD>(size), &buffer);
    BYTE* target = nullptr;
    if (SUCCEEDED(hr)) hr = buffer->Lock(&target, nullptr, nullptr);
    if (SUCCEEDED(hr)) { std::memcpy(target, data, size); hr = buffer->Unlock(); }
    if (SUCCEEDED(hr)) hr = buffer->SetCurrentLength(static_cast<DWORD>(size));
    if (SUCCEEDED(hr)) hr = sample->AddBuffer(buffer.Get());
    if (SUCCEEDED(hr)) hr = sample->SetSampleTime(timestamp);
    if (SUCCEEDED(hr)) hr = sample->SetSampleDuration(duration);
    if (SUCCEEDED(hr)) hr = writer_->WriteSample(audio_stream_, sample.Get());
    if (SUCCEEDED(hr)) last_audio_timestamp_ = timestamp;
    return hr;
}

HRESULT HevcWriter::finish() {
    if (!started_) return MF_E_INVALIDREQUEST;
    const HRESULT hr = writer_->Finalize();
    writer_.Reset();
    CloseHandle(file_guard_);
    file_guard_ = INVALID_HANDLE_VALUE;
    started_ = false;
    MFShutdown();
    return hr;
}

}
