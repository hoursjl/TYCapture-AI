#pragma once
#include <windows.h>
#include "avi_master.h"

namespace tycapture {
struct RecordingSettings {
    unsigned int limit_seconds = 0;
    unsigned int hevc_mbps = 0;
    AviMaster avi_master = AviMaster::None;
};
HRESULT save_recording_settings(HKEY key, const RecordingSettings& settings);
HRESULT load_recording_settings(HKEY key, RecordingSettings& settings);
}
