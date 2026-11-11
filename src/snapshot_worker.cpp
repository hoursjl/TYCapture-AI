#include "snapshot_worker.h"
#include "snapshot_timestamp.h"
#include <new>
#include <system_error>
#include <utility>

namespace tycapture {

SnapshotWorker::SnapshotWorker(Save save) : save_(std::move(save)) {}
SnapshotWorker::~SnapshotWorker() { if (thread_.joinable()) thread_.join(); }

HRESULT SnapshotWorker::start(VideoFrame frame, ImageFormat format, std::wstring path, std::uint64_t generation, bool timestamp) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (outstanding_) return HRESULT_FROM_WIN32(ERROR_BUSY);
    outstanding_ = true;
    completed_ = false;
    try {
        thread_ = std::thread([this, frame = std::move(frame), format, path = std::move(path), generation, timestamp]() mutable {
            SnapshotResult result{};
            result.generation = generation;
            result.hr = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
            if (SUCCEEDED(result.hr)) {
                try {
                    if (timestamp) result.hr = stamp_snapshot_time(frame);
                    if (SUCCEEDED(result.hr)) result.hr = save_(frame, format, path, result.path);
                }
                catch (const std::bad_alloc&) { result.hr = E_OUTOFMEMORY; }
                catch (...) { result.hr = E_FAIL; }
                CoUninitialize();
            }
            std::lock_guard<std::mutex> guard(mutex_);
            result_ = std::move(result);
            completed_ = true;
        });
    } catch (const std::system_error&) {
        outstanding_ = false;
        return E_FAIL;
    } catch (const std::bad_alloc&) {
        outstanding_ = false;
        return E_OUTOFMEMORY;
    }
    return S_OK;
}

bool SnapshotWorker::poll(SnapshotResult& result) {
    {
        std::lock_guard<std::mutex> lock(mutex_);
        if (!completed_) return false;
        result = std::move(result_);
        completed_ = false;
    }
    thread_.join();
    std::lock_guard<std::mutex> lock(mutex_);
    outstanding_ = false;
    return true;
}

bool SnapshotWorker::busy() {
    std::lock_guard<std::mutex> lock(mutex_);
    return outstanding_;
}

}
