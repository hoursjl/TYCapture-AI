#include "identity_codec.h"
#include <cassert>

int main() {
    std::string encoded;
    std::wstring decoded;
    const std::wstring input = L"@device:\u6444\u50cf\u5934";
    assert(SUCCEEDED(tycapture::encode_identity(input, encoded)));
    assert(SUCCEEDED(tycapture::decode_identity(encoded, decoded)) && decoded == input);
    assert(FAILED(tycapture::decode_identity("Zg", decoded)));
    assert(FAILED(tycapture::decode_identity("YQ==\n", decoded)));
    assert(FAILED(tycapture::decode_identity("AA==", decoded)));
    assert(FAILED(tycapture::decode_identity("/w==", decoded)));
    assert(FAILED(tycapture::encode_identity(L"", encoded)));
}
