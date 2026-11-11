#pragma once

#include <string>
#include <vector>

namespace tycapture {

struct VideoDevice {
    std::wstring id;
    std::wstring name;
};

std::vector<VideoDevice> enumerate_video_devices();
std::vector<VideoDevice> enumerate_audio_devices();
std::vector<VideoDevice> enumerate_video_compressors();
std::vector<VideoDevice> enumerate_audio_compressors();

}
