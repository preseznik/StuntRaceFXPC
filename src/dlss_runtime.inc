class DlssRuntime {
    SrfDlss11* feature{};
    std::filesystem::path data_directory;

    static void check_result(std::uint32_t result,const char* operation) {
        if(result==srf_dlss_success)return;
        std::ostringstream message;
        message<<"DLSS "<<operation<<" failed (NGX 0x"<<std::hex<<result
               <<"). DLSS requires nvngx_dlss.dll and a supported NVIDIA RTX GPU and driver.";
        throw std::runtime_error(message.str());
    }
public:
    DlssRuntime()=default;
    DlssRuntime(const DlssRuntime&)=delete;
    DlssRuntime& operator=(const DlssRuntime&)=delete;
    ~DlssRuntime() {srf_dlss11_destroy(feature);}
    SrfDlssSize resize(ID3D11DeviceContext* context,UINT width,UINT height,TemporalQuality quality) {
        if(data_directory.empty()) {
            const auto* local=_wgetenv(L"LOCALAPPDATA");
            data_directory=(local?std::filesystem::path(local):std::filesystem::temp_directory_path())/"StuntRaceFXPC"/"NGX";
            std::filesystem::create_directories(data_directory);
        }
        srf_dlss11_destroy(std::exchange(feature,nullptr));
        SrfDlssSize render{};
        constexpr char project_id[]="874dd834-a7bd-45ed-b64e-4b8b433921bf";
        check_result(srf_dlss11_create_v2(context,project_id,data_directory.c_str(),{width,height},quality,&render,&feature),"creation");
        return render;
    }
    void dispatch(const SrfDlssFrame& frame) const {
        check_result(srf_dlss11_evaluate_v2(feature,&frame),"evaluation");
    }
};
