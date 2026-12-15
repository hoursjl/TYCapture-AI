#pragma once

#include <windows.h>
#include <cstddef>
#include <string>
#include <vector>

struct AiAssetView {
    const unsigned char* data = nullptr;
    size_t size = 0;
};

struct AiAssets {
    AiAssetView encoder, decoder;
    std::wstring runtime_path;
    AiAssetView tracking_backbone, tracking_head;
    AiAssetView detection_model;
};

struct AiCachedFile {
    std::wstring name;
    AiAssetView bytes;
    std::string sha256;
};

HRESULT materialize_ai_files(const std::vector<AiCachedFile>& files,
                             const std::wstring& directory);
HRESULT load_ai_assets(AiAssets& assets);
