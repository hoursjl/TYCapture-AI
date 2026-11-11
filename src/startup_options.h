#pragma once
#include <string>
#include <vector>

namespace tycapture {
struct StartupOptions {
    bool capture = false;
    bool snapshot = false;
    bool close = false;
    bool debug = false;
    bool has_video_device = false;
    unsigned int video_device = 0;
    unsigned int snapshot_delay_ms = 0;
};
bool parse_startup_options(const std::vector<std::wstring>& arguments, StartupOptions& result);
}
