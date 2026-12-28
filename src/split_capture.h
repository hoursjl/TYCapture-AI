#pragma once

#include "split_frame_assembler.h"
#include "split_frame_hub.h"
#include <array>
#include <memory>
#include <string>
#include <vector>

namespace tycapture {

// Per-slot state of one split source, reported to the agent interface.
struct SplitSlotStatus {
    unsigned int slot = 0;
    std::wstring device_id;
    unsigned int zoom_percent = 100;
    double focus_x = 0.5, focus_y = 0.5;
    bool mirror = false;
    bool driver_zoom = false;
    long driver_zoom_value = 0;
};

// All methods must be called on the window-owning thread.
class SplitCapture {
public:
    ~SplitCapture();
    SplitCapture() = default;
    SplitCapture(const SplitCapture&) = delete;
    SplitCapture& operator=(const SplitCapture&) = delete;
    HRESULT start(const std::vector<std::wstring>& device_ids, unsigned int slots,
                  unsigned int width, unsigned int height, HWND parent);
    void stop();
    HRESULT refresh(std::uint64_t session, std::uint64_t max_age_ms);
    HRESULT get_frame(std::uint64_t session, std::uint64_t max_age_ms,
                      std::uint64_t after_sequence, VideoFrame& output) const;
    HRESULT adjust_zoom(unsigned int slot, int direction, double pointer_x, double pointer_y,
                        bool& driver, unsigned int& percent, VideoControl& control);
    // Read the crop without querying hardware controls on the input path.
    bool zoom_view(unsigned int slot, unsigned int& percent, double& x, double& y) const;
    void set_zoom_focus(unsigned int slot, double focus_x, double focus_y);
    HRESULT set_mirror(unsigned int slot, bool enabled);
    bool slot_status(unsigned int slot, SplitSlotStatus& status) const;
    bool mirror(unsigned int slot) const { return slot < slots_ && mirrors_[slot]; }
    Preview* source_preview(unsigned int slot) const { return has_source(slot) ? sources_[slot].get() : nullptr; }
    bool has_source(unsigned int slot) const { return slot < slots_ && sources_[slot] != nullptr; }
    unsigned int slots() const { return slots_; }
    bool running() const { return session_ != 0; }
    std::uint64_t session_id() const { return session_; }
    std::uint64_t geometry_revision() const { return geometry_revision_; }
    std::uint64_t published_geometry_revision() const { return published_geometry_revision_; }
    RECT image_rect(unsigned int slot) const { return slot < slots_ ? image_rects_[slot] : RECT{}; }
private:
    std::array<std::unique_ptr<Preview>, 4> sources_;
    std::array<HWND, 4> hosts_{};
    SplitFrameAssembler assembler_;
    SplitFrameHub hub_;
    std::array<unsigned int, 4> zoom_percent_{{100, 100, 100, 100}};
    std::array<double, 4> focus_x_{{0.5, 0.5, 0.5, 0.5}};
    std::array<double, 4> focus_y_{{0.5, 0.5, 0.5, 0.5}};
    std::array<bool, 4> mirrors_{{false, false, false, false}};
    unsigned int slots_ = 0;
    std::uint64_t session_ = 0, counter_ = 0, published_sequence_ = 0;
    std::uint64_t geometry_revision_ = 1, published_geometry_revision_ = 0;
    std::array<RECT,4> image_rects_{};
};
}
