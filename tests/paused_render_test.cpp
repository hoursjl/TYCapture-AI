#include "paused_render.h"
#include <cassert>

int main() {
    HDC dc = CreateCompatibleDC(nullptr);
    BITMAPINFO info{};
    info.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    info.bmiHeader.biWidth = 4; info.bmiHeader.biHeight = -2;
    info.bmiHeader.biPlanes = 1; info.bmiHeader.biBitCount = 32; info.bmiHeader.biCompression = BI_RGB;
    void* bits = nullptr;
    HBITMAP bitmap = CreateDIBSection(dc, &info, DIB_RGB_COLORS, &bits, nullptr, 0);
    assert(dc && bitmap && bits);
    HGDIOBJ original = SelectObject(dc, bitmap);
    tycapture::VideoFrame frame{};
    frame.width = 2; frame.height = 2; frame.stride = 8;
    frame.pixels = {0, 0, 255, 0, 255, 0, 0, 0, 255, 0, 0, 255, 255, 255, 0, 0};
    RECT bounds{0, 0, 4, 2}, target{1, 0, 3, 2};
    assert(tycapture::draw_paused_frame(dc, bounds, target, &frame));
    GdiFlush();
    auto* pixels = static_cast<unsigned char*>(bits);
    assert(pixels[0] == 0 && pixels[1] == 0 && pixels[2] == 0);
    assert(pixels[4] == 0 && pixels[5] == 0 && pixels[6] == 255);
    assert(pixels[20] == 255 && pixels[21] == 0 && pixels[22] == 0);
    frame.bottom_up = true;
    assert(tycapture::draw_paused_frame(dc, bounds, target, &frame));
    GdiFlush();
    assert(pixels[4] == 255 && pixels[5] == 0 && pixels[6] == 0);
    frame.pixels.clear();
    assert(!tycapture::draw_paused_frame(dc, bounds, target, &frame));
    frame.width = 4; frame.height = 4; frame.stride = 12; frame.bottom_up = false;
    frame.pixels.resize(48);
    for (int y = 0; y < 4; ++y) for (int x = 0; x < 4; ++x) frame.pixels[y * 12 + x * 3 + 2] = static_cast<unsigned char>(y * 40 + x * 10);
    assert(tycapture::draw_paused_frame(dc, bounds, target, &frame, true));
    GdiFlush();
    assert(pixels[6] == 50 && pixels[10] == 60 && pixels[22] == 90 && pixels[26] == 100);
    frame.height = 5; frame.bottom_up = false; frame.pixels.resize(60);
    for (int y = 0; y < 5; ++y) for (int x = 0; x < 4; ++x) frame.pixels[y * 12 + x * 3 + 2] = static_cast<unsigned char>(y * 40 + x * 10);
    assert(tycapture::draw_paused_frame(dc, bounds, target, &frame, true));
    GdiFlush();
    assert(pixels[6] == 50 && pixels[10] == 60 && pixels[22] == 90 && pixels[26] == 100);
    frame.height = 5; frame.bottom_up = true; frame.pixels.resize(60);
    for (int y = 0; y < 5; ++y) for (int x = 0; x < 4; ++x) frame.pixels[(4 - y) * 12 + x * 3 + 2] = static_cast<unsigned char>(y * 40 + x * 10);
    assert(tycapture::draw_paused_frame(dc, bounds, target, &frame, true));
    GdiFlush();
    assert(pixels[6] == 50 && pixels[10] == 60 && pixels[22] == 90 && pixels[26] == 100);
    SelectObject(dc, original);
    DeleteObject(bitmap);
    DeleteDC(dc);
}
