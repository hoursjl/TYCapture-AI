#include "still_branch.h"
#include <cassert>

int main() {
    tycapture::StillBranch branch;
    tycapture::CapturedFrame frame;
    assert(branch.attach(nullptr, nullptr, nullptr) == E_POINTER);
    assert(branch.trigger() == VFW_E_NOT_CONNECTED);
    assert(branch.copy(frame) == VFW_E_NOT_CONNECTED);
    assert(branch.copy_event(0, frame) == VFW_E_NOT_CONNECTED);
    assert(branch.pop_event(frame) == VFW_E_NOT_CONNECTED);
    assert(branch.enable_external() == VFW_E_NOT_CONNECTED);
    assert(branch.restore_external() == VFW_E_NOT_CONNECTED);
    branch.reset();
    assert(branch.trigger() == VFW_E_NOT_CONNECTED);
}
