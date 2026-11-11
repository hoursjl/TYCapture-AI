#pragma once
#include "frame_crop.h"
#include <array>

namespace tycapture {
class FocusSelection {
public:
    void arm(VideoFrame frame, std::array<RECT,4> regions, unsigned int count);
    void cancel();
    bool armed() const { return armed_; }
    bool dragging() const { return dragging_; }
    const VideoFrame* frame() const { return armed_ ? &frame_ : nullptr; }
    bool begin_drag(POINT point, const RECT& display);
    void move(POINT point) { last_=point; }
    bool bounds(const RECT& display, RECT& roi) const;
    int slot() const { return slot_; }
private:
    bool armed_=false, dragging_=false;
    VideoFrame frame_;
    std::array<RECT,4> regions_{};
    unsigned int count_=0;
    int slot_=-1;
    POINT first_{},last_{};
};
void draw_focus_rect(HDC dc, const RECT& display, long width, long height, const RECT& roi);
}
