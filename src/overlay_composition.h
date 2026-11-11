#pragma once
#include "overlay_image.h"

namespace tycapture {
HRESULT compose_preview_overlay(const OverlayImage* image, unsigned int width, unsigned int height,
                                unsigned char opacity, bool crosshair, OverlayImage& result);
}
