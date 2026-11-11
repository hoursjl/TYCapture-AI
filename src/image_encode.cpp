#include "image_encode.h"
#include <wincodec.h>
#include <wrl/client.h>
#include <limits>
#include <new>

using Microsoft::WRL::ComPtr;

namespace tycapture {

HRESULT encode_image(const VideoFrame& frame, ImageFormat format, IStream* output) {
    if (!output) return E_POINTER;
    if (frame.width <= 0 || frame.height <= 0 || frame.stride <= 0) return E_INVALIDARG;
    const auto row = static_cast<unsigned long long>(frame.width) * 3;
    const auto total = static_cast<unsigned long long>(frame.stride) * frame.height;
    if (frame.stride != ((row + 3) & ~3ULL) || total > 256ULL * 1024 * 1024 || total > frame.pixels.size()) return E_INVALIDARG;
    const GUID* container = nullptr;
    switch (format) {
    case ImageFormat::Bmp: container = &GUID_ContainerFormatBmp; break;
    case ImageFormat::Png: container = &GUID_ContainerFormatPng; break;
    case ImageFormat::Jpeg: container = &GUID_ContainerFormatJpeg; break;
    default: return E_INVALIDARG;
    }
    std::vector<unsigned char> top_down;
    try {
        top_down.resize(static_cast<size_t>(total));
        for (long y = 0; y < frame.height; ++y) {
            const long input_y = frame.bottom_up ? frame.height - 1 - y : y;
            memcpy(top_down.data() + static_cast<size_t>(y) * frame.stride,
                   frame.pixels.data() + static_cast<size_t>(input_y) * frame.stride,
                   static_cast<size_t>(frame.stride));
        }
    } catch (const std::bad_alloc&) { return E_OUTOFMEMORY; }

    ComPtr<IWICImagingFactory> factory;
    HRESULT hr = CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&factory));
    ComPtr<IWICBitmapEncoder> encoder;
    if (SUCCEEDED(hr)) hr = factory->CreateEncoder(*container, nullptr, &encoder);
    if (SUCCEEDED(hr)) hr = encoder->Initialize(output, WICBitmapEncoderNoCache);
    ComPtr<IWICBitmapFrameEncode> encoded;
    if (SUCCEEDED(hr)) hr = encoder->CreateNewFrame(&encoded, nullptr);
    if (SUCCEEDED(hr)) hr = encoded->Initialize(nullptr);
    if (SUCCEEDED(hr)) hr = encoded->SetSize(static_cast<UINT>(frame.width), static_cast<UINT>(frame.height));
    WICPixelFormatGUID pixel_format = GUID_WICPixelFormat24bppBGR;
    if (SUCCEEDED(hr)) hr = encoded->SetPixelFormat(&pixel_format);
    ComPtr<IWICBitmap> bitmap;
    if (SUCCEEDED(hr)) hr = factory->CreateBitmapFromMemory(static_cast<UINT>(frame.width), static_cast<UINT>(frame.height),
        GUID_WICPixelFormat24bppBGR, static_cast<UINT>(frame.stride), static_cast<UINT>(total), top_down.data(), &bitmap);
    ComPtr<IWICBitmapSource> source;
    if (SUCCEEDED(hr)) hr = bitmap.As(&source);
    if (SUCCEEDED(hr) && pixel_format != GUID_WICPixelFormat24bppBGR) {
        ComPtr<IWICFormatConverter> converter;
        hr = factory->CreateFormatConverter(&converter);
        if (SUCCEEDED(hr)) hr = converter->Initialize(source.Get(), pixel_format, WICBitmapDitherTypeNone, nullptr, 0, WICBitmapPaletteTypeCustom);
        if (SUCCEEDED(hr)) hr = converter.As(&source);
    }
    if (SUCCEEDED(hr)) hr = encoded->WriteSource(source.Get(), nullptr);
    if (SUCCEEDED(hr)) hr = encoded->Commit();
    if (SUCCEEDED(hr)) hr = encoder->Commit();
    return hr;
}

}
