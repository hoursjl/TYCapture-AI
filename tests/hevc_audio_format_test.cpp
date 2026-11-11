#include "hevc_audio_format.h"
#include <dshow.h>
#include <mmreg.h>
#include <cassert>

int main() {
    WAVEFORMATEX basic{};
    basic.wFormatTag = WAVE_FORMAT_PCM;
    basic.nChannels = 2;
    basic.nSamplesPerSec = 48000;
    basic.wBitsPerSample = 16;
    basic.nBlockAlign = 4;
    basic.nAvgBytesPerSec = 192000;
    tycapture::PcmAudioFormat result{};
    assert(tycapture::describe_hevc_audio(reinterpret_cast<const BYTE*>(&basic), sizeof(basic), result));
    assert(result.samples_per_second == 48000 && result.channels == 2 && result.bits_per_sample == 16);
    assert(tycapture::describe_hevc_audio(reinterpret_cast<const BYTE*>(&basic), offsetof(WAVEFORMATEX, cbSize), result));
    assert(!tycapture::describe_hevc_audio(reinterpret_cast<const BYTE*>(&basic), offsetof(WAVEFORMATEX, cbSize) - 1, result));
    WAVEFORMATEXTENSIBLE extended{};
    extended.Format = basic;
    extended.Format.wFormatTag = WAVE_FORMAT_EXTENSIBLE;
    extended.Format.cbSize = sizeof(extended) - sizeof(WAVEFORMATEX);
    extended.Samples.wValidBitsPerSample = 16;
    extended.dwChannelMask = SPEAKER_FRONT_LEFT | SPEAKER_FRONT_RIGHT;
    extended.SubFormat = MEDIASUBTYPE_PCM;
    assert(tycapture::describe_hevc_audio(reinterpret_cast<const BYTE*>(&extended), sizeof(extended), result));
    assert(!tycapture::describe_hevc_audio(reinterpret_cast<const BYTE*>(&extended), sizeof(extended) - 1, result));
    extended.Format.cbSize = 0;
    assert(!tycapture::describe_hevc_audio(reinterpret_cast<const BYTE*>(&extended), sizeof(extended), result));
    extended.Format.cbSize = 256;
    assert(!tycapture::describe_hevc_audio(reinterpret_cast<const BYTE*>(&extended), sizeof(extended), result));
    extended.Format.cbSize = sizeof(extended) - sizeof(WAVEFORMATEX);
    extended.SubFormat = MEDIASUBTYPE_IEEE_FLOAT;
    assert(!tycapture::describe_hevc_audio(reinterpret_cast<const BYTE*>(&extended), sizeof(extended), result));
    extended.SubFormat = MEDIASUBTYPE_PCM;
    extended.Samples.wValidBitsPerSample = 12;
    assert(!tycapture::describe_hevc_audio(reinterpret_cast<const BYTE*>(&extended), sizeof(extended), result));
    extended.Samples.wValidBitsPerSample = 16;
    extended.dwChannelMask = SPEAKER_BACK_LEFT | SPEAKER_BACK_RIGHT;
    assert(!tycapture::describe_hevc_audio(reinterpret_cast<const BYTE*>(&extended), sizeof(extended), result));
    basic.nBlockAlign = 2;
    assert(!tycapture::describe_hevc_audio(reinterpret_cast<const BYTE*>(&basic), sizeof(basic), result));
    basic.nBlockAlign = 4;
    basic.nAvgBytesPerSec = 1;
    assert(!tycapture::describe_hevc_audio(reinterpret_cast<const BYTE*>(&basic), sizeof(basic), result));
}
