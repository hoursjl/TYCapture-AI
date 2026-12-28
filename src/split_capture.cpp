#include "split_capture.h"
#include "split_source_effects.h"
#include "split_zoom.h"
#include <limits>
#include <new>

namespace tycapture {
SplitCapture::~SplitCapture() { stop(); }

HRESULT SplitCapture::start(const std::vector<std::wstring>& device_ids, unsigned int slots,
                            unsigned int width, unsigned int height, HWND parent) {
    if (running()) return VFW_E_WRONG_STATE;
    if (!IsWindow(parent) || (slots != 1 && slots != 2 && slots != 4) || device_ids.size() != slots) return E_INVALIDARG;
    bool present = false;
    for (size_t i = 0; i < device_ids.size(); ++i) {
        if (device_ids[i].empty()) continue;
        present = true;
        for (size_t j = 0; j < i; ++j) if (device_ids[i] == device_ids[j]) return E_INVALIDARG;
    }
    if (!present) return E_INVALIDARG;
    if (counter_ == (std::numeric_limits<std::uint64_t>::max)()) return HRESULT_FROM_WIN32(ERROR_ARITHMETIC_OVERFLOW);
    const std::uint64_t next_session = counter_ + 1;
    HRESULT hr = assembler_.start(next_session, slots, width, height);
    if (FAILED(hr)) return hr;
    hr = hub_.start(next_session);
    if (FAILED(hr)) { assembler_.stop(); return hr; }
    slots_ = slots;
    try {
        for (size_t i = 0; i < device_ids.size(); ++i) {
            if (device_ids[i].empty()) continue;
            hosts_[i] = CreateWindowW(L"STATIC", L"", WS_CHILD, 0, 0, 1, 1, parent, nullptr, GetModuleHandleW(nullptr), nullptr);
            if (!hosts_[i]) { hr = HRESULT_FROM_WIN32(GetLastError()); if (SUCCEEDED(hr)) hr = E_FAIL; break; }
            sources_[i] = std::make_unique<Preview>();
            sources_[i]->configure_control_memory(L"Software\\TYcapture-AI", false);
            hr = sources_[i]->start(device_ids[i], hosts_[i]);
            if (FAILED(hr)) break;
        }
    } catch (const std::bad_alloc&) { hr = E_OUTOFMEMORY; }
    if (FAILED(hr)) { stop(); return hr; }
    counter_ = session_ = next_session;
    return S_OK;
}

void SplitCapture::stop() {
    for (auto& source : sources_) { if (source) source->stop(); source.reset(); }
    for (auto& host : hosts_) { if (host && IsWindow(host)) DestroyWindow(host); host = nullptr; }
    assembler_.stop(); hub_.stop(); slots_ = 0; session_ = 0; published_sequence_ = 0;
    zoom_percent_.fill(100); mirrors_.fill(false);
    focus_x_.fill(0.5); focus_y_.fill(0.5);
}

HRESULT SplitCapture::refresh(std::uint64_t session, std::uint64_t max_age_ms) {
    if (!running()) return VFW_E_NOT_CONNECTED;
    if (session != session_) return HRESULT_FROM_WIN32(ERROR_REVISION_MISMATCH);
    std::array<VideoFrame, 4> frames;
    std::vector<const VideoFrame*> inputs;
    try {
        inputs.reserve(slots_);
        for (size_t i = 0; i < slots_; ++i) {
            if (!sources_[i]) { inputs.push_back(nullptr); continue; }
            const HRESULT hr = sources_[i]->get_frame(frames[i], max_age_ms);
            if (FAILED(hr)) return hr;
            if (zoom_percent_[i] > 100 || mirrors_[i]) {
                const HRESULT effect_hr = apply_split_source_effects(frames[i], zoom_percent_[i], mirrors_[i], focus_x_[i], focus_y_[i]);
                if (FAILED(effect_hr)) return effect_hr;
            }
            inputs.push_back(&frames[i]);
        }
        VideoFrame composite;
        HRESULT hr = assembler_.compose(inputs, session, GetTickCount64(), max_age_ms, published_sequence_, composite);
        if (SUCCEEDED(hr)) hr = hub_.publish(session, composite);
    if (SUCCEEDED(hr)) {
        bool changed=false;
        for (unsigned int slot=0; slot<slots_; ++slot) {
            const RECT image=inputs[slot] ? split_image_rect(static_cast<unsigned int>(composite.width),
                static_cast<unsigned int>(composite.height),slots_,slot,inputs[slot]->width,inputs[slot]->height) : RECT{};
            if (!EqualRect(&image_rects_[slot],&image)) changed=true;
            image_rects_[slot]=image;
        }
        if (changed) ++geometry_revision_;
        published_geometry_revision_=geometry_revision_;
        published_sequence_ = composite.sequence;
    }
        return hr;
    } catch (const std::bad_alloc&) { return E_OUTOFMEMORY; }
}

HRESULT SplitCapture::set_mirror(unsigned int slot, bool enabled) {
    if (!running()) return VFW_E_NOT_CONNECTED;
    if (slot >= slots_ || !sources_[slot]) return HRESULT_FROM_WIN32(ERROR_NOT_FOUND);
    if (mirrors_[slot] != enabled) ++geometry_revision_;
    mirrors_[slot] = enabled;
    return S_OK;
}

bool SplitCapture::slot_status(unsigned int slot, SplitSlotStatus& status) const {
    if (!running() || slot >= slots_ || !sources_[slot]) return false;
    status.slot = slot;
    status.device_id = sources_[slot]->device_id();
    status.zoom_percent = zoom_percent_[slot];
    status.focus_x=focus_x_[slot]; status.focus_y=focus_y_[slot];
    status.mirror = mirrors_[slot];
    status.driver_zoom = false;
    status.driver_zoom_value = 0;
    VideoControl control{};
    if (SUCCEEDED(sources_[slot]->get_camera_control(CameraControl_Zoom, control))) {
        status.driver_zoom = true;
        status.driver_zoom_value = control.value;
    }
    return true;
}

bool SplitCapture::zoom_view(unsigned int slot, unsigned int& percent, double& x, double& y) const {
    if (!has_source(slot)) return false;
    percent = zoom_percent_[slot];
    x = focus_x_[slot];
    y = focus_y_[slot];
    return true;
}

HRESULT SplitCapture::adjust_zoom(unsigned int slot, int direction, double pointer_x, double pointer_y,
                                  bool& driver, unsigned int& percent, VideoControl& control) {
    driver = false; control = {}; percent = 100;
    if (!running()) return VFW_E_NOT_CONNECTED;
    if (slot >= slots_ || !sources_[slot]) return HRESULT_FROM_WIN32(ERROR_NOT_FOUND);
    percent = zoom_percent_[slot];
    if (!direction) return S_OK;
    const unsigned int next = split_zoom_step(percent, direction);
    if (next == percent) return S_OK;
    focus_x_[slot] = anchored_zoom_focus(focus_x_[slot], pointer_x, percent, next);
    focus_y_[slot] = anchored_zoom_focus(focus_y_[slot], pointer_y, percent, next);
    ++geometry_revision_;
    percent = zoom_percent_[slot] = next;
    return S_OK;
}

void SplitCapture::set_zoom_focus(unsigned int slot, double focus_x, double focus_y) {
    if (slot >= slots_) return;
    if (!(focus_x >= 0.0 && focus_x <= 1.0)) focus_x = 0.5;
    if (!(focus_y >= 0.0 && focus_y <= 1.0)) focus_y = 0.5;
    if (focus_x_[slot] != focus_x || focus_y_[slot] != focus_y) ++geometry_revision_;
    focus_x_[slot] = focus_x;
    focus_y_[slot] = focus_y;
}

HRESULT SplitCapture::get_frame(std::uint64_t session, std::uint64_t max_age_ms,
                                std::uint64_t after_sequence, VideoFrame& output) const {
    return hub_.copy(session, GetTickCount64(), max_age_ms, after_sequence, output);
}
}
