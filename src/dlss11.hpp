#pragma once

#include <cstdint>
#include "temporal_quality.hpp"

struct ID3D11DeviceContext;
struct ID3D11Texture2D;
struct SrfDlss11;

#if defined(SRF_DLSS_EXPORTS)
#define SRF_DLSS_API __declspec(dllexport)
#else
#define SRF_DLSS_API
#endif

inline constexpr std::uint32_t srf_dlss_success = 1;

struct SrfDlssSize {
    std::uint32_t width;
    std::uint32_t height;
};

struct SrfDlssFrame {
    ID3D11Texture2D* color;
    ID3D11Texture2D* reversed_depth;
    ID3D11Texture2D* motion;
    ID3D11Texture2D* output;
    ID3D11Texture2D* bias_current_color;
    float jitter_x;
    float jitter_y;
    std::uint32_t reset_history;
};

// This bridge owns one feature per process on an immediate D3D11 context.
// Call on the render thread and destroy before unloading the DLL. The caller
// supplies single-sample images and unbinds their RTVs, DSVs and UAVs.
// Motion stores unjittered offsets from the current pixel to the previous view,
// in render-size pixels. Jitter uses the same units, with positive Y down.
// Functions that return a status preserve the NGX result for diagnostics.
extern "C" {
SRF_DLSS_API std::uint32_t srf_dlss11_create_v2(ID3D11DeviceContext*, const char* project_id,
    const wchar_t* data_directory, SrfDlssSize output, TemporalQuality, SrfDlssSize* render, SrfDlss11** instance);
SRF_DLSS_API std::uint32_t srf_dlss11_evaluate_v2(SrfDlss11*, const SrfDlssFrame*);
SRF_DLSS_API void srf_dlss11_destroy(SrfDlss11*);
}

#undef SRF_DLSS_API
