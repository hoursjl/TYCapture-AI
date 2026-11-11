#pragma once

#include <windows.h>
#include <wmsdk.h>

namespace tycapture {
HRESULT create_wmv9_profile(long width, long height, long long frame_interval_100ns, bool audio, IWMProfile** result);
}
