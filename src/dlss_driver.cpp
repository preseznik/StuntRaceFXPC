#include "dlss11.hpp"

#include <windows.h>
#include <d3d11.h>
#include <dxgi.h>
#include <wrl/client.h>

#include <bit>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <memory>

namespace {
using Microsoft::WRL::ComPtr;
namespace fs = std::filesystem;
using Status = std::uint32_t;
constexpr Status bad_input = 0xbad00005;
constexpr Status unavailable = 0xbad00001;
constexpr unsigned driver_api_version = 0x15;
constexpr unsigned super_resolution = 1;
constexpr int render_resolution_motion = 1 << 1;
constexpr int reversed_depth = 1 << 3;

// The driver uses the MSVC x64 vtable order, which lists the Set and Get
// overloads in reverse declaration order. Confirmed with a compiler ABI dump.
class Parameters {
    enum Slot { write_resource = 2, write_int = 3, write_unsigned = 4, write_float = 6,
                read_pointer = 8, read_int = 11, read_unsigned = 12 };
    template<Slot slot, class Result, class Value>
    Result call(const char* name, Value value) {
        const FARPROC* table = nullptr;
        std::memcpy(&table, this, sizeof(table));
        return std::bit_cast<Result (*)(Parameters*, const char*, Value)>(table[slot])(this, name, value);
    }
public:
    void set(const char* key, unsigned value) { call<write_unsigned, void>(key, value); }
    void set(const char* key, int value) { call<write_int, void>(key, value); }
    void set(const char* key, float value) { call<write_float, void>(key, value); }
    void set(const char* key, ID3D11Resource* value) { call<write_resource, void>(key, value); }
    Status get(const char* key, int& value) { return call<read_int, Status>(key, &value); }
    Status get(const char* key, unsigned& value) { return call<read_unsigned, Status>(key, &value); }
    Status get(const char* key, void*& value) { return call<read_pointer, Status>(key, &value); }
};

struct Feature;

struct DriverOptions {
    const wchar_t* const* search_dirs{};
    unsigned search_dir_count{};
    void* internal{};
    void (*logger)(const char*, int, unsigned){};
    int log_level{};
    bool only_callback{};
};
static_assert(sizeof(DriverOptions) == 40);

void log_driver(const char* message, int, unsigned) {
    if (message) std::fprintf(stderr, "NGX: %s\n", message);
}

struct Driver {
    HMODULE module{};
    Status (*initialize)(const char*, int, const char*, const wchar_t*, ID3D11Device*, unsigned, const DriverOptions*){};
    Status (*shutdown)(){};
    Status (*capabilities)(Parameters**){};
    Status (*destroy_parameters)(Parameters*){};
    Status (*create)(ID3D11DeviceContext*, unsigned, const Parameters*, Feature**){};
    Status (*evaluate)(ID3D11DeviceContext*, const Feature*, const Parameters*, void*){};
    Status (*release)(Feature*){};

    ~Driver() { if (module) FreeLibrary(module); }

    template<class Function>
    bool bind(Function& function, const char* name) {
        function = std::bit_cast<Function>(GetProcAddress(module, name));
        return function != nullptr;
    }

    bool open(const fs::path& path) {
        module = LoadLibraryExW(path.c_str(), nullptr, LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR | LOAD_LIBRARY_SEARCH_SYSTEM32);
        return module && bind(initialize, "NVSDK_NGX_D3D11_Init_ProjectID") &&
            bind(shutdown, "NVSDK_NGX_D3D11_Shutdown") &&
            bind(capabilities, "NVSDK_NGX_D3D11_GetCapabilityParameters") &&
            bind(destroy_parameters, "NVSDK_NGX_D3D11_DestroyParameters") &&
            bind(create, "NVSDK_NGX_D3D11_CreateFeature") &&
            bind(evaluate, "NVSDK_NGX_D3D11_EvaluateFeature") &&
            bind(release, "NVSDK_NGX_D3D11_ReleaseFeature");
    }
};

fs::path module_path(HMODULE module) {
    wchar_t path[32768];
    const auto length = GetModuleFileNameW(module, path, static_cast<DWORD>(std::size(path)));
    return length && length < std::size(path) ? fs::path(path) : fs::path{};
}

fs::path installed_core() {
    constexpr wchar_t key[] = L"SYSTEM\\CurrentControlSet\\Services\\nvlddmkm\\Parameters\\NGXCore";
    wchar_t path[32768];
    DWORD bytes = sizeof(path);
    if (RegGetValueW(HKEY_LOCAL_MACHINE, key, L"NGXPath", RRF_RT_REG_SZ, nullptr, path, &bytes) != ERROR_SUCCESS)
        return {};
    wchar_t system[MAX_PATH];
    const auto length = GetSystemDirectoryW(system, static_cast<UINT>(std::size(system)));
    if (!length || length >= std::size(system)) return {};
    const auto driver_store = fs::canonical(fs::path(system) / L"DriverStore" / L"FileRepository");
    const auto file = fs::canonical(fs::path(path) / L"_nvngx.dll");
    if (_wcsicmp(file.parent_path().parent_path().c_str(), driver_store.c_str()) != 0) return {};
    return file;
}

bool is_nvidia(ID3D11Device* device) {
    ComPtr<IDXGIDevice> dxgi;
    ComPtr<IDXGIAdapter> adapter;
    DXGI_ADAPTER_DESC description{};
    return SUCCEEDED(device->QueryInterface(IID_PPV_ARGS(&dxgi))) && SUCCEEDED(dxgi->GetAdapter(&adapter)) &&
        SUCCEEDED(adapter->GetDesc(&description)) && description.VendorId == 0x10de;
}

Status report(const char* stage, Status status) {
    if (status != srf_dlss_success) std::fprintf(stderr, "Driver NGX %s returned 0x%08x\n", stage, status);
    return status;
}

int driver_quality(TemporalQuality preset) {
    switch (preset) {
    case TemporalQuality::quality: return 2;
    case TemporalQuality::balanced: return 1;
    case TemporalQuality::performance: return 0;
    }
    return -1;
}
}

struct SrfDlss11 {
    Driver driver;
    ComPtr<ID3D11DeviceContext> context;
    ComPtr<ID3D11Device> device;
    Parameters* parameters{};
    Feature* feature{};
    std::wstring directory;
    const wchar_t* search_path{};
    DriverOptions options;
    SrfDlssSize input{};
    bool initialized{};
    bool reset = true;

    ~SrfDlss11() {
        if (feature) report("release", driver.release(feature));
        if (parameters) report("destroy parameters", driver.destroy_parameters(parameters));
        if (initialized) report("shutdown", driver.shutdown());
    }
};

Status srf_dlss11_create_v2(ID3D11DeviceContext* context, const char* project_id, const wchar_t* data_directory,
                          SrfDlssSize output, TemporalQuality preset, SrfDlssSize* render, SrfDlss11** instance) {
    if (render) *render = {};
    if (instance) *instance = nullptr;
    const int quality = driver_quality(preset);
    if (!context || !project_id || !data_directory || !render || !instance || !output.width || !output.height ||
        quality < 0 || context->GetType() != D3D11_DEVICE_CONTEXT_IMMEDIATE) return bad_input;

    try {
        auto state = std::make_unique<SrfDlss11>();
        state->context = context;
        context->GetDevice(&state->device);
        if (!is_nvidia(state->device.Get())) return report("adapter vendor", unavailable);

        const auto* selected = _wgetenv(L"SRF_USER_DLSS_DLL");
        const auto supplied = selected && *selected ? fs::path(selected) : module_path(nullptr).parent_path() / L"nvngx_dlss.dll";
        if (!supplied.is_absolute() || _wcsicmp(supplied.filename().c_str(), L"nvngx_dlss.dll") != 0 ||
            !fs::is_regular_file(supplied)) return report("missing nvngx_dlss.dll", unavailable);
        const auto core = installed_core();
        if (core.empty() || !state->driver.open(core)) return report("load driver core", unavailable);
        std::fprintf(stderr, "Driver NGX core: %ls\n", core.c_str());

        state->directory = supplied.parent_path().wstring();
        state->search_path = state->directory.c_str();
        state->options = {&state->search_path, 1, nullptr, log_driver, 1, true};
        auto status = state->driver.initialize(project_id, 0, "0.1", data_directory, state->device.Get(),
                                               driver_api_version, &state->options);
        if (status != srf_dlss_success) return report("initialize", status);
        state->initialized = true;
        status = state->driver.capabilities(&state->parameters);
        if (status != srf_dlss_success || !state->parameters) return report("capabilities", status == 1 ? unavailable : status);

        auto& params = *state->parameters;
        int available = 0;
        if (params.get("SuperSampling.Available", available) != srf_dlss_success || !available)
            return report("DLSS unavailable", unavailable);

        void* query_settings = nullptr;
        status = params.get("DLSSOptimalSettingsCallback", query_settings);
        if (status != srf_dlss_success || !query_settings)
            return report("optimal settings callback", status == srf_dlss_success ? unavailable : status);
        params.set("Width", output.width);
        params.set("Height", output.height);
        params.set("PerfQualityValue", quality);
        params.set("RTXValue", 0);
        status = std::bit_cast<Status (*)(Parameters*)>(query_settings)(&params);
        if (status != srf_dlss_success) return report("optimal settings", status);
        if (params.get("OutWidth", state->input.width) != srf_dlss_success ||
            params.get("OutHeight", state->input.height) != srf_dlss_success ||
            !state->input.width || !state->input.height || state->input.width > output.width || state->input.height > output.height)
            return report("invalid render size", bad_input);
        params.set("Width", state->input.width);
        params.set("Height", state->input.height);
        params.set("OutWidth", output.width);
        params.set("OutHeight", output.height);
        params.set("DLSS.Feature.Create.Flags", render_resolution_motion | reversed_depth);
        status = state->driver.create(context, super_resolution, &params, &state->feature);
        if (status != srf_dlss_success || !state->feature) return report("create feature", status == 1 ? unavailable : status);

        const auto feature_module = GetModuleHandleW(L"nvngx_dlss.dll");
        std::error_code error;
        const auto loaded = feature_module ? module_path(feature_module) : fs::path{};
        if (loaded.empty() || !fs::equivalent(loaded, supplied, error)) return report("verify supplied DLSS module", unavailable);
        std::fprintf(stderr, "Driver NGX feature module: %ls\n", loaded.c_str());

        params.set("MV.Scale.X", 1.f);
        params.set("MV.Scale.Y", 1.f);
        params.set("DLSS.Pre.Exposure", 1.f);
        params.set("DLSS.Exposure.Scale", 1.f);
        params.set("DLSS.Render.Subrect.Dimensions.Width", state->input.width);
        params.set("DLSS.Render.Subrect.Dimensions.Height", state->input.height);
        *render = state->input;
        *instance = state.release();
        return srf_dlss_success;
    } catch (const std::exception& error) {
        std::fprintf(stderr, "Driver NGX setup: %s\n", error.what());
        return unavailable;
    }
}

Status srf_dlss11_evaluate_v2(SrfDlss11* state, const SrfDlssFrame* frame) {
    if (!state || !frame || !frame->color || !frame->output || !frame->reversed_depth || !frame->motion ||
        !std::isfinite(frame->jitter_x) || !std::isfinite(frame->jitter_y)) return bad_input;

    auto& params = *state->parameters;
    params.set("Color", frame->color);
    params.set("Output", frame->output);
    params.set("Depth", frame->reversed_depth);
    params.set("MotionVectors", frame->motion);
    params.set("DLSS.Input.Bias.Current.Color.Mask", frame->bias_current_color);
    params.set("Jitter.Offset.X", frame->jitter_x);
    params.set("Jitter.Offset.Y", frame->jitter_y);
    params.set("Reset", int(state->reset || frame->reset_history));
    const auto status = state->driver.evaluate(state->context.Get(), state->feature, &params, nullptr);
    state->reset = status != srf_dlss_success;
    return report("evaluate", status);
}

void srf_dlss11_destroy(SrfDlss11* instance) { delete instance; }
