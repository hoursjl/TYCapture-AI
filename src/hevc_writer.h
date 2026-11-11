#pragma once

#include <windows.h>
#include <mfidl.h>
#include <mfreadwrite.h>
#include <wrl/client.h>
#include <cstddef>
#include <cstdint>
#include <string>

namespace tycapture {

struct PcmAudioFormat {
    unsigned int samples_per_second;
    unsigned int channels;
    unsigned int bits_per_sample;
};

class HevcWriter {
public:
    HevcWriter() = default;
    HevcWriter(const HevcWriter&) = delete;
    HevcWriter& operator=(const HevcWriter&) = delete;
    ~HevcWriter();
    HRESULT open(const std::wstring& path, int width, int height, std::int64_t interval, unsigned int bitrate, const PcmAudioFormat* audio = nullptr, bool bottom_up = true);
    HRESULT write_video(const unsigned char* data, std::size_t size, std::int64_t timestamp);
    HRESULT write_audio(const unsigned char* data, std::size_t size, std::int64_t timestamp, std::int64_t duration);
    HRESULT finish();

private:
    Microsoft::WRL::ComPtr<IMFSinkWriter> writer_;
    HANDLE file_guard_ = INVALID_HANDLE_VALUE;
    DWORD stream_ = 0;
    DWORD frame_size_ = 0;
    DWORD stride_ = 0;
    unsigned int height_ = 0;
    bool bottom_up_ = true;
    DWORD audio_stream_ = 0;
    unsigned int audio_block_align_ = 0;
    std::int64_t interval_ = 0;
    std::int64_t last_timestamp_ = -1;
    std::int64_t last_audio_timestamp_ = -1;
    bool started_ = false;
};

}
