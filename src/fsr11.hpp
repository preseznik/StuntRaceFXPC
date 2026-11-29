#pragma once

#include <cstdint>
#include "temporal_quality.hpp"

struct HWND__;
struct ID3D11Device;
struct ID3D11DeviceContext;
struct ID3D11Texture2D;
struct SrfFsr11;

struct SrfFsrTargets {
    std::uint32_t width,height;
    ID3D11Texture2D* color;
    ID3D11Texture2D* depth;
    ID3D11Texture2D* motion;
    ID3D11Texture2D* reactive;
    char version[48];
};

struct SrfFsrFrame {
    float jitter_x,jitter_y;
    float frame_ms;
    float vertical_fov;
    float meters_per_unit;
    std::uint32_t reset;
};

#ifdef SRF_FSR_EXPORTS
#define SRF_FSR_API __declspec(dllexport)
#else
#define SRF_FSR_API
#endif

// Called on the render thread. Successful creation and resize transfer a COM
// reference for each returned D3D11 interface. The bridge owns GPU scheduling.
extern "C" {
SRF_FSR_API int srf_fsr11_create(const wchar_t* directory,HWND__*,ID3D11Device**,ID3D11DeviceContext**,SrfFsr11**) noexcept;
SRF_FSR_API int srf_fsr11_resize_v2(SrfFsr11*,std::uint32_t width,std::uint32_t height,TemporalQuality,SrfFsrTargets*) noexcept;
SRF_FSR_API void srf_fsr11_begin_scene(SrfFsr11*) noexcept;
SRF_FSR_API int srf_fsr11_upscale(SrfFsr11*,const SrfFsrFrame*,ID3D11Texture2D* desktop) noexcept;
SRF_FSR_API int srf_fsr11_present(SrfFsr11*,ID3D11Texture2D* desktop,std::uint32_t sync_interval) noexcept;
SRF_FSR_API void srf_fsr11_destroy(SrfFsr11*) noexcept;
SRF_FSR_API const char* srf_fsr11_error() noexcept;
}

#undef SRF_FSR_API
