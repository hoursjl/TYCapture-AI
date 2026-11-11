#include "focus_selection.h"
#include <utility>

namespace tycapture {
void FocusSelection::arm(VideoFrame frame, std::array<RECT,4> regions, unsigned int count) {
    frame_=std::move(frame); regions_=regions; count_=count <= 4 ? count : 0;
    armed_=count_ != 0; dragging_=false; slot_=-1;
}
void FocusSelection::cancel() { armed_=dragging_=false; slot_=-1; frame_={}; }
bool FocusSelection::begin_drag(POINT point, const RECT& display) {
    if (!armed_ || !PtInRect(&display,point) || display.right <= display.left || display.bottom <= display.top) return false;
    const POINT pixel{static_cast<long>(static_cast<long long>(point.x-display.left)*frame_.width/(display.right-display.left)),
                      static_cast<long>(static_cast<long long>(point.y-display.top)*frame_.height/(display.bottom-display.top))};
    for (unsigned int i=0; i<count_; ++i) if (PtInRect(&regions_[i],pixel)) {
        first_=last_=point; slot_=static_cast<int>(i); dragging_=true; return true;
    }
    return false;
}
bool FocusSelection::bounds(const RECT& display, RECT& roi) const {
    return dragging_ && slot_ >= 0 && selection_frame_rect(display,first_,last_,frame_.width,frame_.height,
                                                         regions_[static_cast<size_t>(slot_)],roi);
}
void draw_focus_rect(HDC dc, const RECT& display, long width, long height, const RECT& roi) {
    if (!dc || width <= 0 || height <= 0) return;
    const long dw=display.right-display.left, dh=display.bottom-display.top;
    RECT box{display.left+static_cast<long>(static_cast<long long>(roi.left)*dw/width),
             display.top+static_cast<long>(static_cast<long long>(roi.top)*dh/height),
             display.left+static_cast<long>((static_cast<long long>(roi.right)*dw+width-1)/width),
             display.top+static_cast<long>((static_cast<long long>(roi.bottom)*dh+height-1)/height)};
    HPEN pen=CreatePen(PS_SOLID,2,RGB(60,220,190));
    if (!pen) return;
    const auto old_pen=SelectObject(dc,pen), old_brush=SelectObject(dc,GetStockObject(NULL_BRUSH));
    Rectangle(dc,box.left,box.top,box.right,box.bottom);
    SelectObject(dc,old_brush); SelectObject(dc,old_pen); DeleteObject(pen);
}
}
