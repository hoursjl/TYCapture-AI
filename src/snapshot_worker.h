#pragma once

#include "numbered_snapshot.h"
#include <functional>
#include <mutex>
#include <thread>

namespace tycapture {

struct SnapshotResult {
    std::uint64_t generation = 0;
    HRESULT hr = E_PENDING;
    std::wstring path;
};

class SnapshotWorker {
public:
    using Save = std::function<HRESULT(const VideoFrame&, ImageFormat, const std::wstring&, std::wstring&)>;
    explicit SnapshotWorker(Save save = save_numbered_snapshot);
    ~SnapshotWorker();
    SnapshotWorker(const SnapshotWorker&) = delete;
    SnapshotWorker& operator=(const SnapshotWorker&) = delete;
    HRESULT start(VideoFrame frame, ImageFormat format, std::wstring path, std::uint64_t generation, bool timestamp = false);
    bool poll(SnapshotResult& result);
    bool busy();
private:
    Save save_;
    std::mutex mutex_;
    std::thread thread_;
    bool outstanding_ = false;
    bool completed_ = false;
    SnapshotResult result_;
};

}
