#include "overlay_image.h"
#include <wincodec.h>
#include <wrl/client.h>
#include <new>
#include <utility>

namespace tycapture {
HRESULT decode_overlay_image(IStream* stream, OverlayImage& result) {
    if (!stream) return E_INVALIDARG;
    try {
        Microsoft::WRL::ComPtr<IWICImagingFactory> factory;
        Microsoft::WRL::ComPtr<IWICBitmapDecoder> decoder;
        Microsoft::WRL::ComPtr<IWICBitmapFrameDecode> frame;
        Microsoft::WRL::ComPtr<IWICFormatConverter> converter;
        HRESULT hr = CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&factory));
        if (SUCCEEDED(hr)) hr = factory->CreateDecoderFromStream(stream, nullptr, WICDecodeMetadataCacheOnLoad, &decoder);
        GUID container{};
        if (SUCCEEDED(hr)) hr = decoder->GetContainerFormat(&container);
        if (SUCCEEDED(hr) && container != GUID_ContainerFormatPng && container != GUID_ContainerFormatJpeg && container != GUID_ContainerFormatBmp) return HRESULT_FROM_WIN32(ERROR_NOT_SUPPORTED);
        if (SUCCEEDED(hr)) hr = decoder->GetFrame(0, &frame);
        UINT width = 0, height = 0;
        if (SUCCEEDED(hr)) hr = frame->GetSize(&width, &height);
        if (FAILED(hr)) return hr;
        const auto size = static_cast<unsigned long long>(width) * height * 4;
        if (!width || !height || width > 8192 || height > 8192 || size > 64ULL * 1024 * 1024) return HRESULT_FROM_WIN32(ERROR_FILE_TOO_LARGE);
        hr = factory->CreateFormatConverter(&converter);
        if (SUCCEEDED(hr)) hr = converter->Initialize(frame.Get(), GUID_WICPixelFormat32bppBGRA, WICBitmapDitherTypeNone, nullptr, 0, WICBitmapPaletteTypeCustom);
        if (FAILED(hr)) return hr;
        OverlayImage image; image.width = width; image.height = height; image.bgra.resize(static_cast<size_t>(size));
        hr = converter->CopyPixels(nullptr, width * 4, static_cast<UINT>(size), image.bgra.data());
        if (FAILED(hr)) return hr;
        result = std::move(image);
        return S_OK;
    } catch (const std::bad_alloc&) { return E_OUTOFMEMORY; }
}

HRESULT load_overlay_image(const std::wstring& path, OverlayImage& result) {
    if (path.empty() || path.find(L'\0') != std::wstring::npos) return E_INVALIDARG;
    Microsoft::WRL::ComPtr<IWICImagingFactory> factory;
    Microsoft::WRL::ComPtr<IWICStream> stream;
    HRESULT hr = CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&factory));
    if (SUCCEEDED(hr)) hr = factory->CreateStream(&stream);
    if (SUCCEEDED(hr)) hr = stream->InitializeFromFilename(path.c_str(), GENERIC_READ);
    return FAILED(hr) ? hr : decode_overlay_image(stream.Get(), result);
}
}
