#include "paused_render.h"
#include <cassert>

int main() {
    HDC dc = CreateCompatibleDC(nullptr);
    BITMAPINFO info{}; info.bmiHeader.biSize = sizeof(BITMAPINFOHEADER); info.bmiHeader.biWidth = 8; info.bmiHeader.biHeight = -8;
    info.bmiHeader.biPlanes = 1; info.bmiHeader.biBitCount = 32; info.bmiHeader.biCompression = BI_RGB;
    void* bits = nullptr; HBITMAP bitmap = CreateDIBSection(dc, &info, DIB_RGB_COLORS, &bits, nullptr, 0);
    assert(dc && bitmap && bits);
    HGDIOBJ old = SelectObject(dc, bitmap);
    HBRUSH blue = CreateSolidBrush(RGB(0, 0, 255)); RECT area{0, 0, 8, 8}; assert(blue && FillRect(dc, &area, blue)); DeleteObject(blue);
    tycapture::OverlayImage red{1, 1, {0, 0, 255, 255}};
    assert(tycapture::draw_paused_picture(dc, area, 8, 8, red, 128));
    assert(GdiFlush());
    const auto* pixel = static_cast<const BYTE*>(bits) + (4 * 8 + 4) * 4;
    assert(pixel[0] >= 126 && pixel[0] <= 128 && pixel[1] == 0 && pixel[2] >= 127 && pixel[2] <= 129);
    assert(!tycapture::draw_paused_picture(nullptr, area, 8, 8, red, 128));
    SelectObject(dc, old); DeleteObject(bitmap); DeleteDC(dc);
}
