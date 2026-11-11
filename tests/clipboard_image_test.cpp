#include "preview.h"
#include <cassert>
#include <cstring>

#include "clipboard_image.h"

int main() {
    tycapture::VideoFrame frame{};
    frame.width = 2; frame.height = 2; frame.stride = 8;
    frame.pixels = {1, 2, 3, 4, 5, 6, 0, 0, 7, 8, 9, 10, 11, 12, 0, 0};
    HGLOBAL memory = nullptr;
    assert(SUCCEEDED(tycapture::make_clipboard_dib(frame, &memory)) && memory);
    auto* data = static_cast<unsigned char*>(GlobalLock(memory));
    assert(data);
    auto* header = reinterpret_cast<BITMAPINFOHEADER*>(data);
    assert(header->biSize == sizeof(BITMAPINFOHEADER) && header->biWidth == 2 && header->biHeight == -2);
    assert(header->biPlanes == 1 && header->biBitCount == 24 && header->biCompression == BI_RGB);
    assert(std::memcmp(data + sizeof(BITMAPINFOHEADER), frame.pixels.data(), frame.pixels.size()) == 0);
    GlobalUnlock(memory);
    GlobalFree(memory);
    frame.bottom_up = true;
    assert(SUCCEEDED(tycapture::make_clipboard_dib(frame, &memory)));
    data = static_cast<unsigned char*>(GlobalLock(memory));
    assert(data && reinterpret_cast<BITMAPINFOHEADER*>(data)->biHeight == 2);
    assert(std::memcmp(data + sizeof(BITMAPINFOHEADER), frame.pixels.data(), frame.pixels.size()) == 0);
    GlobalUnlock(memory);
    GlobalFree(memory);
    frame.pixels.pop_back();
    memory = reinterpret_cast<HGLOBAL>(1);
    assert(FAILED(tycapture::make_clipboard_dib(frame, &memory)) && memory == nullptr);
    assert(tycapture::make_clipboard_dib(frame, nullptr) == E_POINTER);
    assert(tycapture::copy_frame_to_clipboard(nullptr, frame) == E_INVALIDARG);
}
