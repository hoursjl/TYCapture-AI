#pragma once
#include "preview.h"
#include <string>

namespace tycapture {
struct RecordingTarget {
    std::wstring path;
    RecordingFormat format = RecordingFormat::HevcMp4;
};
HRESULT save_recording_target(HKEY key, const RecordingTarget& target);
HRESULT load_recording_target(HKEY key, RecordingTarget& target);
HRESULT next_recording_path(const RecordingTarget& target, std::wstring& path);
}
