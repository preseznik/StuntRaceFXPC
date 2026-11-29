class FsrRuntime {
    HMODULE library{};
    decltype(&srf_fsr11_create) create{};
    decltype(&srf_fsr11_resize_v2) resize_targets{};
    decltype(&srf_fsr11_begin_scene) begin{};
    decltype(&srf_fsr11_upscale) upscale{};
    decltype(&srf_fsr11_present) swap{};
    decltype(&srf_fsr11_destroy) destroy{};
    decltype(&srf_fsr11_error) error{};
    SrfFsr11* backend{};

    template<class Function>
    void bind(Function& function,const char* name) {
        function=reinterpret_cast<Function>(GetProcAddress(library,name));
        if(!function)throw std::runtime_error("The FSR bridge has an incompatible interface.");
    }
    void require(int ok) const {
        if(!ok)throw std::runtime_error(std::string("FSR: ")+error());
    }
public:
    struct Targets {
        UINT width,height;
        std::string version;
        ComPtr<ID3D11Texture2D> color,depth,motion,reactive;
    };
    FsrRuntime()=default;
    FsrRuntime(const FsrRuntime&)=delete;
    FsrRuntime& operator=(const FsrRuntime&)=delete;
    ~FsrRuntime() {
        if(backend)destroy(backend);
        if(library)FreeLibrary(library);
    }
    void initialize(HWND window,ID3D11Device** device,ID3D11DeviceContext** context) {
        const auto directory=renderer_executable_directory();
        library=LoadLibraryExW((directory/"srf_fsr11.dll").c_str(),nullptr,
            LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR|LOAD_LIBRARY_SEARCH_SYSTEM32);
        if(!library)throw std::runtime_error("Could not load srf_fsr11.dll beside srf_preview.exe (Windows error "+std::to_string(GetLastError())+").");
        bind(create,"srf_fsr11_create");
        bind(resize_targets,"srf_fsr11_resize_v2");
        bind(begin,"srf_fsr11_begin_scene");
        bind(upscale,"srf_fsr11_upscale");
        bind(swap,"srf_fsr11_present");
        bind(destroy,"srf_fsr11_destroy");
        bind(error,"srf_fsr11_error");
        require(create(directory.c_str(),window,device,context,&backend));
    }
    Targets resize(UINT width,UINT height,TemporalQuality quality) const {
        SrfFsrTargets raw{};
        require(resize_targets(backend,width,height,quality,&raw));
        Targets result{raw.width,raw.height,{},{},{},{},{}};
        result.color.Attach(raw.color);
        result.depth.Attach(raw.depth);
        result.motion.Attach(raw.motion);
        result.reactive.Attach(raw.reactive);
        result.version=raw.version;
        return result;
    }
    void begin_scene() const {begin(backend);}
    void dispatch(const SrfFsrFrame& frame,ID3D11Texture2D* desktop) const {require(upscale(backend,&frame,desktop));}
    void present(ID3D11Texture2D* desktop,UINT sync) const {require(swap(backend,desktop,sync));}
};
