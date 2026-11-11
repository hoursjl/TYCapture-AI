#pragma once
#include <dshow.h>

namespace tycapture {
enum class AviMaster { None, Video, Audio };
HRESULT set_avi_master(IBaseFilter* mux, AviMaster master);
}
