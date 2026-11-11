#include "focus_target.h"
#include <limits>
#include <utility>

namespace tycapture {
HRESULT FocusTarget::select(FocusTargetSnapshot selected) {
    if (!selected.session || selected.frame_width <= 0 || selected.frame_height <= 0 ||
        selected.roi.left < 0 || selected.roi.top < 0 || selected.roi.right > selected.frame_width ||
        selected.roi.bottom > selected.frame_height || selected.roi.right <= selected.roi.left ||
        selected.roi.bottom <= selected.roi.top || selected.roi.right-selected.roi.left < 2 ||
        selected.roi.bottom-selected.roi.top < 2 || (selected.split ? selected.slot < 0 || selected.slot > 3 : selected.slot != -1)) return E_INVALIDARG;
    if (state_.target_revision == (std::numeric_limits<std::uint64_t>::max)()) return HRESULT_FROM_WIN32(ERROR_ARITHMETIC_OVERFLOW);
    selected.target_revision = state_.target_revision + 1;
    selected.active = true; selected.reason.clear();
    state_ = std::move(selected);
    return S_OK;
}
void FocusTarget::invalidate(const char* reason) {
    if (!state_.active) return;
    state_.active = false;
    if (state_.target_revision != (std::numeric_limits<std::uint64_t>::max)()) ++state_.target_revision;
    state_.reason = reason;
}
void FocusTarget::clear() { invalidate("cleared"); }
void FocusTarget::synchronize(bool split, std::uint64_t session, std::uint64_t geometry) {
    if (state_.active && (state_.split != split || state_.session != session)) invalidate("session_changed");
    else if (state_.active && state_.view_revision != geometry) invalidate("view_changed");
}
HRESULT FocusTarget::validate(bool split, std::uint64_t session, std::uint64_t geometry, std::uint64_t revision) const {
    if (revision != state_.target_revision || state_.split != split || state_.session != session ||
        state_.view_revision != geometry) return HRESULT_FROM_WIN32(ERROR_REVISION_MISMATCH);
    return state_.active ? S_OK : HRESULT_FROM_WIN32(ERROR_NOT_FOUND);
}
}
