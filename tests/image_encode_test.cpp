#include "image_encode.h"
#include <wincodec.h>
#include <wrl/client.h>
#include <cassert>

using Microsoft::WRL::ComPtr;

int main() {
    assert(SUCCEEDED(CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED)));
    {
        tycapture::VideoFrame frame{};
        frame.width = 2; frame.height = 2; frame.stride = 8; frame.bottom_up = true;
        frame.pixels = {0, 0, 255, 0, 255, 0, 0, 0, 255, 0, 0, 255, 255, 255, 0, 0};
        for (auto format : {tycapture::ImageFormat::Bmp, tycapture::ImageFormat::Png, tycapture::ImageFormat::Jpeg}) {
            ComPtr<IStream> stream;
            assert(SUCCEEDED(CreateStreamOnHGlobal(nullptr, TRUE, &stream)));
            assert(SUCCEEDED(tycapture::encode_image(frame, format, stream.Get())));
            LARGE_INTEGER zero{};
            assert(SUCCEEDED(stream->Seek(zero, STREAM_SEEK_SET, nullptr)));
            ComPtr<IWICImagingFactory> factory;
            assert(SUCCEEDED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&factory))));
            ComPtr<IWICBitmapDecoder> decoder;
            assert(SUCCEEDED(factory->CreateDecoderFromStream(stream.Get(), nullptr, WICDecodeMetadataCacheOnLoad, &decoder)));
            ComPtr<IWICBitmapFrameDecode> decoded;
            assert(SUCCEEDED(decoder->GetFrame(0, &decoded)));
            UINT width = 0, height = 0;
            assert(SUCCEEDED(decoded->GetSize(&width, &height)) && width == 2 && height == 2);
            if (format != tycapture::ImageFormat::Jpeg) {
                ComPtr<IWICFormatConverter> converter;
                assert(SUCCEEDED(factory->CreateFormatConverter(&converter)));
                assert(SUCCEEDED(converter->Initialize(decoded.Get(), GUID_WICPixelFormat24bppBGR, WICBitmapDitherTypeNone, nullptr, 0, WICBitmapPaletteTypeCustom)));
                unsigned char pixels[16]{};
                assert(SUCCEEDED(converter->CopyPixels(nullptr, 8, sizeof(pixels), pixels)));
                assert(pixels[0] == 255 && pixels[1] == 0 && pixels[2] == 0);
                assert(pixels[8] == 0 && pixels[9] == 0 && pixels[10] == 255);
            }
        }
        frame.bottom_up = false;
        ComPtr<IStream> top_stream;
        assert(SUCCEEDED(CreateStreamOnHGlobal(nullptr, TRUE, &top_stream)));
        assert(SUCCEEDED(tycapture::encode_image(frame, tycapture::ImageFormat::Png, top_stream.Get())));
        LARGE_INTEGER start{};
        assert(SUCCEEDED(top_stream->Seek(start, STREAM_SEEK_SET, nullptr)));
        ComPtr<IWICImagingFactory> factory;
        assert(SUCCEEDED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&factory))));
        ComPtr<IWICBitmapDecoder> decoder;
        assert(SUCCEEDED(factory->CreateDecoderFromStream(top_stream.Get(), nullptr, WICDecodeMetadataCacheOnLoad, &decoder)));
        ComPtr<IWICBitmapFrameDecode> decoded;
        assert(SUCCEEDED(decoder->GetFrame(0, &decoded)));
        ComPtr<IWICFormatConverter> converter;
        assert(SUCCEEDED(factory->CreateFormatConverter(&converter)));
        assert(SUCCEEDED(converter->Initialize(decoded.Get(), GUID_WICPixelFormat24bppBGR, WICBitmapDitherTypeNone, nullptr, 0, WICBitmapPaletteTypeCustom)));
        unsigned char pixels[16]{};
        assert(SUCCEEDED(converter->CopyPixels(nullptr, 8, sizeof(pixels), pixels)));
        assert(pixels[0] == 0 && pixels[1] == 0 && pixels[2] == 255);
        assert(pixels[8] == 255 && pixels[9] == 0 && pixels[10] == 0);
        frame.pixels.clear();
        ComPtr<IStream> stream;
        assert(SUCCEEDED(CreateStreamOnHGlobal(nullptr, TRUE, &stream)));
        assert(FAILED(tycapture::encode_image(frame, tycapture::ImageFormat::Png, stream.Get())));
    }
    CoUninitialize();
}
