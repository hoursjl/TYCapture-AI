#include "device_catalog.h"

#include <cassert>
#include <iostream>
#include <set>

int wmain() {
    const auto devices = tycapture::enumerate_video_devices();
    std::set<std::wstring> ids;
    for (const auto& device : devices) {
        assert(!device.name.empty());
        assert(!device.id.empty());
        assert(ids.insert(device.id).second);
    }
    std::wcout << L"Video devices: " << devices.size() << L'\n';
    ids.clear();
    const auto audio = tycapture::enumerate_audio_devices();
    for (const auto& device : audio) {
        assert(!device.name.empty());
        assert(!device.id.empty());
        assert(ids.insert(device.id).second);
    }
    std::wcout << L"Audio devices: " << audio.size() << L'\n';
    ids.clear();
    const auto compressors = tycapture::enumerate_video_compressors();
    for (const auto& compressor : compressors) {
        assert(!compressor.name.empty());
        assert(!compressor.id.empty());
        assert(ids.insert(compressor.id).second);
    }
    std::wcout << L"Video compressors: " << compressors.size() << L'\n';
}
