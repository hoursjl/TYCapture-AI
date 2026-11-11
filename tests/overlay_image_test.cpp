#include "overlay_image.h"
#include "image_encode.h"
#include <wincodec.h>
#include <wrl/client.h>
#include <cassert>

using Microsoft::WRL::ComPtr;

int main() {
    assert(SUCCEEDED(CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED)));
    {
        ComPtr<IWICImagingFactory> factory;
        assert(SUCCEEDED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&factory))));
        ComPtr<IStream> stream; assert(SUCCEEDED(CreateStreamOnHGlobal(nullptr, TRUE, &stream)));
        ComPtr<IWICBitmapEncoder> encoder; assert(SUCCEEDED(factory->CreateEncoder(GUID_ContainerFormatPng, nullptr, &encoder)));
        assert(SUCCEEDED(encoder->Initialize(stream.Get(), WICBitmapEncoderNoCache)));
        ComPtr<IWICBitmapFrameEncode> frame; assert(SUCCEEDED(encoder->CreateNewFrame(&frame, nullptr)));
        assert(SUCCEEDED(frame->Initialize(nullptr)) && SUCCEEDED(frame->SetSize(3, 1)));
        WICPixelFormatGUID format = GUID_WICPixelFormat32bppBGRA;
        assert(SUCCEEDED(frame->SetPixelFormat(&format)) && format == GUID_WICPixelFormat32bppBGRA);
        BYTE source[] = {0, 0, 0, 0, 40, 80, 120, 128, 10, 20, 30, 255};
        assert(SUCCEEDED(frame->WritePixels(1, sizeof(source), sizeof(source), source)));
        assert(SUCCEEDED(frame->Commit()) && SUCCEEDED(encoder->Commit()));
        LARGE_INTEGER zero{}; assert(SUCCEEDED(stream->Seek(zero, STREAM_SEEK_SET, nullptr)));
        tycapture::OverlayImage image;
        assert(SUCCEEDED(tycapture::decode_overlay_image(stream.Get(), image)));
        assert(image.width == 3 && image.height == 1 && image.bgra.size() == sizeof(source));
        assert(image.bgra[3] == 0 && image.bgra[4] == 40 && image.bgra[5] == 80 && image.bgra[6] == 120 && image.bgra[7] == 128 && image.bgra[11] == 255);
        const auto original = image.bgra;
        assert(tycapture::decode_overlay_image(nullptr, image) == E_INVALIDARG && image.bgra == original);
        ComPtr<IStream> invalid; assert(SUCCEEDED(CreateStreamOnHGlobal(nullptr, TRUE, &invalid)));
        const BYTE garbage[] = {1, 2, 3, 4}; ULONG written = 0;
        assert(SUCCEEDED(invalid->Write(garbage, sizeof(garbage), &written)) && written == sizeof(garbage));
        assert(SUCCEEDED(invalid->Seek(zero, STREAM_SEEK_SET, nullptr)));
        assert(FAILED(tycapture::decode_overlay_image(invalid.Get(), image)) && image.bgra == original);
        wchar_t temp[MAX_PATH]{}; assert(GetTempPathW(MAX_PATH, temp));
        const std::wstring path = std::wstring(temp) + L"tycapture-overlay-test-" + std::to_wstring(GetCurrentProcessId()) + L".png";
        HANDLE file = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr);
        assert(file != INVALID_HANDLE_VALUE);
        assert(SUCCEEDED(stream->Seek(zero, STREAM_SEEK_SET, nullptr)));
        BYTE data[4096]{}; ULONG read = 0; DWORD count = 0;
        assert(SUCCEEDED(stream->Read(data, sizeof(data), &read)) && read > 0);
        assert(WriteFile(file, data, read, &count, nullptr) && count == read && CloseHandle(file));
        assert(SUCCEEDED(tycapture::load_overlay_image(path, image)) && image.bgra == original);
        assert(DeleteFileW(path.c_str()));
        ComPtr<IStream> large; assert(SUCCEEDED(CreateStreamOnHGlobal(nullptr, TRUE, &large)));
        ComPtr<IWICBitmapEncoder> large_encoder; assert(SUCCEEDED(factory->CreateEncoder(GUID_ContainerFormatPng, nullptr, &large_encoder)));
        assert(SUCCEEDED(large_encoder->Initialize(large.Get(), WICBitmapEncoderNoCache)));
        ComPtr<IWICBitmapFrameEncode> large_frame; assert(SUCCEEDED(large_encoder->CreateNewFrame(&large_frame, nullptr)));
        assert(SUCCEEDED(large_frame->Initialize(nullptr)) && SUCCEEDED(large_frame->SetSize(8193, 1)));
        format = GUID_WICPixelFormat32bppBGRA; assert(SUCCEEDED(large_frame->SetPixelFormat(&format)));
        std::vector<BYTE> large_pixels(8193 * 4, 0);
        assert(SUCCEEDED(large_frame->WritePixels(1, static_cast<UINT>(large_pixels.size()), static_cast<UINT>(large_pixels.size()), large_pixels.data())));
        assert(SUCCEEDED(large_frame->Commit()) && SUCCEEDED(large_encoder->Commit()));
        assert(SUCCEEDED(large->Seek(zero, STREAM_SEEK_SET, nullptr)));
        assert(tycapture::decode_overlay_image(large.Get(), image) == HRESULT_FROM_WIN32(ERROR_FILE_TOO_LARGE) && image.bgra == original);
        tycapture::VideoFrame photo{}; photo.width = 2; photo.height = 2; photo.stride = 8; photo.pixels.assign(16, 100);
        for (const auto type : {tycapture::ImageFormat::Bmp, tycapture::ImageFormat::Jpeg}) {
            ComPtr<IStream> input; assert(SUCCEEDED(CreateStreamOnHGlobal(nullptr, TRUE, &input)));
            assert(SUCCEEDED(tycapture::encode_image(photo, type, input.Get())));
            assert(SUCCEEDED(input->Seek(zero, STREAM_SEEK_SET, nullptr)));
            assert(SUCCEEDED(tycapture::decode_overlay_image(input.Get(), image)));
            assert(image.width == 2 && image.height == 2 && image.bgra.size() == 16);
            for (size_t i = 3; i < image.bgra.size(); i += 4) assert(image.bgra[i] == 255);
        }
    }
    CoUninitialize();
}
