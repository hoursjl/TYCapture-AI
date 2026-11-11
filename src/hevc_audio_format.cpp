#include "hevc_audio_format.h"
#include <dshow.h>
#include <mmreg.h>
#include <algorithm>
#include <cstddef>
#include <cstring>

namespace tycapture {
bool describe_hevc_audio(const BYTE* data, std::size_t size, PcmAudioFormat& result) {
    if (!data || size < offsetof(WAVEFORMATEX, cbSize)) return false;
    WAVEFORMATEX wave{};
    std::memcpy(&wave, data, (std::min)(size, sizeof(wave)));
    if (wave.wFormatTag == WAVE_FORMAT_EXTENSIBLE) {
        if (size < sizeof(WAVEFORMATEXTENSIBLE) || wave.cbSize < sizeof(WAVEFORMATEXTENSIBLE) - sizeof(WAVEFORMATEX) ||
            size < sizeof(WAVEFORMATEX) + static_cast<std::size_t>(wave.cbSize)) return false;
        WAVEFORMATEXTENSIBLE extended{};
        std::memcpy(&extended, data, sizeof(extended));
        if (extended.SubFormat != MEDIASUBTYPE_PCM || extended.Samples.wValidBitsPerSample != 16) return false;
        const DWORD expected = wave.nChannels == 1 ? SPEAKER_FRONT_CENTER : SPEAKER_FRONT_LEFT | SPEAKER_FRONT_RIGHT;
        if (extended.dwChannelMask && extended.dwChannelMask != expected) return false;
    } else if (wave.wFormatTag != WAVE_FORMAT_PCM) return false;
    if (wave.nChannels == 0 || wave.nChannels > 2 || wave.wBitsPerSample != 16 ||
        wave.nSamplesPerSec < 8000 || wave.nSamplesPerSec > 192000 ||
        wave.nBlockAlign != wave.nChannels * 2 || wave.nAvgBytesPerSec != wave.nSamplesPerSec * wave.nBlockAlign) return false;
    result = {wave.nSamplesPerSec, wave.nChannels, wave.wBitsPerSample};
    return true;
}
}
