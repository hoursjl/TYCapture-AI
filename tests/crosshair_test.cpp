#include "crosshair.h"
#include <cassert>

int main() {
    HDC dc = CreateCompatibleDC(nullptr);
    assert(dc);
    BITMAPINFO info{};
    info.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    info.bmiHeader.biWidth = 21; info.bmiHeader.biHeight = -21;
    info.bmiHeader.biPlanes = 1; info.bmiHeader.biBitCount = 32; info.bmiHeader.biCompression = BI_RGB;
    void* pixels = nullptr;
    HBITMAP bitmap = CreateDIBSection(dc, &info, DIB_RGB_COLORS, &pixels, nullptr, 0);
    assert(bitmap && pixels);
    HGDIOBJ previous = SelectObject(dc, bitmap);
    assert(previous && previous != HGDI_ERROR);
    RECT bounds{2, 2, 19, 19};
    HBRUSH brush = CreateSolidBrush(RGB(255, 0, 255));
    assert(brush && FillRect(dc, &bounds, brush));
    assert(!tycapture::draw_crosshair(nullptr, bounds));
    RECT too_small{0, 0, 2, 2};
    assert(!tycapture::draw_crosshair(dc, too_small));
    assert(tycapture::draw_crosshair(dc, bounds));
    assert(GetPixel(dc, 3, 3) == RGB(255, 0, 255));
    assert(GetPixel(dc, 10, 3) == RGB(255, 255, 255));
    assert(GetPixel(dc, 9, 3) == RGB(0, 0, 0));
    assert(GetPixel(dc, 3, 10) == RGB(255, 255, 255));
    assert(GetPixel(dc, 3, 9) == RGB(0, 0, 0));
    assert(GetPixel(dc, 10, 10) == RGB(255, 255, 255));
    DeleteObject(brush); SelectObject(dc, previous); DeleteObject(bitmap); DeleteDC(dc);
}
