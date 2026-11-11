#pragma once

namespace tycapture {

// This is relative to the driver's minimum, not a calibrated field-of-view measurement.
inline bool driver_zoom_ratio(long value, long minimum, long maximum, double& ratio) {
    if (minimum <= 0 || maximum < minimum || value < minimum || value > maximum) return false;
    ratio = static_cast<double>(value) / static_cast<double>(minimum);
    return true;
}

}
