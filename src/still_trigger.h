#pragma once
#include <windows.h>
#include <dshow.h>

namespace tycapture {
HRESULT trigger_still(IAMVideoControl* control, IPin* pin);
HRESULT enable_external_still(IAMVideoControl* control, IPin* pin, bool& changed, long& original);
HRESULT restore_external_still(IAMVideoControl* control, IPin* pin, bool changed, long original);
}
