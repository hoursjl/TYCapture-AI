#pragma once
#include <windows.h>
#include <cstdint>
#include <string>

namespace tycapture {
struct FocusTargetSnapshot {
    bool active = false, split = false;
    std::uint64_t session = 0, target_revision = 0, view_revision = 0;
    std::uint64_t selection_sequence = 0, selection_received_utc = 0;
    long frame_width = 0, frame_height = 0;
    RECT roi{};
    int slot = -1;
    std::wstring source_id;
    unsigned int zoom_percent = 100;
    bool mirror = false;
    double focus_x = 0.5, focus_y = 0.5;
    std::string reason;
};

// UI-thread ownership keeps selection, invalidation, and frame acquisition ordered.
class FocusTarget {
public:
    const FocusTargetSnapshot& snapshot() const { return state_; }
    HRESULT select(FocusTargetSnapshot selected);
    void invalidate(const char* reason);
    void clear();
    void synchronize(bool split, std::uint64_t session, std::uint64_t geometry);
    HRESULT validate(bool split, std::uint64_t session, std::uint64_t geometry, std::uint64_t revision) const;
private:
    FocusTargetSnapshot state_;
};
}
