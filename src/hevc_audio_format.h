#pragma once
#include "hevc_writer.h"

namespace tycapture {
bool describe_hevc_audio(const BYTE* data, std::size_t size, PcmAudioFormat& result);
}
