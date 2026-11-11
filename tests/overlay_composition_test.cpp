#include "overlay_composition.h"
#include <cassert>

int main() {
    tycapture::OverlayImage source{2, 1, {10, 20, 30, 128, 40, 50, 60, 255}};
    tycapture::OverlayImage canvas;
    assert(SUCCEEDED(tycapture::compose_preview_overlay(&source, 6, 6, 128, false, canvas)));
    assert(canvas.width == 6 && canvas.height == 6 && canvas.bgra.size() == 144);
    const auto pixel = [&](unsigned int x, unsigned int y, unsigned int component) { return canvas.bgra[(y * canvas.width + x) * 4 + component]; };
    assert(pixel(0, 0, 3) == 0);
    assert(pixel(0, 1, 0) == 10 && pixel(0, 1, 3) == 64);
    assert(pixel(5, 1, 0) == 40 && pixel(5, 1, 3) == 128);
    assert(SUCCEEDED(tycapture::compose_preview_overlay(&source, 6, 6, 128, true, canvas)));
    assert(pixel(3, 0, 0) == 255 && pixel(3, 0, 3) == 255);
    assert(pixel(2, 0, 0) == 0 && pixel(2, 0, 3) == 255);
    assert(pixel(0, 3, 0) == 255 && pixel(0, 3, 3) == 255);
    const auto saved = canvas.bgra;
    source.bgra.pop_back();
    assert(FAILED(tycapture::compose_preview_overlay(&source, 6, 6, 128, true, canvas)) && canvas.bgra == saved);
    assert(FAILED(tycapture::compose_preview_overlay(nullptr, 0, 6, 128, true, canvas)) && canvas.bgra == saved);
    assert(FAILED(tycapture::compose_preview_overlay(nullptr, 4097, 4097, 128, false, canvas)) && canvas.bgra == saved);
}
