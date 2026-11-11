#include "startup_options.h"
#include <cassert>

int main() {
    tycapture::StartupOptions options{};
    assert(tycapture::parse_startup_options({}, options));
    assert(!options.capture && !options.snapshot && !options.close && !options.has_video_device);
    assert(!options.debug);
    assert(tycapture::parse_startup_options({L"/DEBUG"}, options) && options.debug);
    assert(!tycapture::parse_startup_options({L"/debug", L"/debug"}, options));
    assert(tycapture::parse_startup_options({L"/VDEVICE:2", L"/SNAP:1500", L"/CLOSE"}, options));
    assert(options.snapshot && !options.capture && options.close && options.has_video_device && options.video_device == 2 && options.snapshot_delay_ms == 1500);
    assert(tycapture::parse_startup_options({L"/snap"}, options) && options.snapshot && options.snapshot_delay_ms == 0);
    assert(tycapture::parse_startup_options({L"/capture", L"/close"}, options) && options.capture && options.close);
    assert(tycapture::parse_startup_options({L"/vdevice:0"}, options) && options.has_video_device && options.video_device == 0);
    assert(!tycapture::parse_startup_options({L"/snap:"}, options));
    assert(!tycapture::parse_startup_options({L"/snap:-1"}, options));
    assert(!tycapture::parse_startup_options({L"/snap:86400001"}, options));
    assert(!tycapture::parse_startup_options({L"/vdevice:2147483648"}, options));
    assert(!tycapture::parse_startup_options({L"/vdevice:1x"}, options));
    assert(!tycapture::parse_startup_options({L"/capture", L"/snap"}, options));
    assert(!tycapture::parse_startup_options({L"/snap", L"/snap:1"}, options));
    assert(!tycapture::parse_startup_options({L"/close", L"/close"}, options));
    assert(!tycapture::parse_startup_options({L"/unknown"}, options));
}
