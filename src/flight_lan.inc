// Eight simulation steps per ordered LAN frame keep events at 120 Hz.
int event_axis(float value) {
    return int(std::lround(std::clamp(value,-1.f,1.f)*127))+128;
}
std::pair<float,float> event_axes(int wire) {
    const auto packed=unsigned(wire+32768);
    return {std::clamp(float(int(packed>>8)-128)/127,-1.f,1.f),
        std::clamp(float(int(packed&255)-128)/127,-1.f,1.f)};
}
unsigned event_side_bits(int direction) { return unsigned(direction<0)|unsigned(direction>0)<<1; }
int event_side_direction(unsigned bits) { return int(bool(bits&2))-int(bool(bits&1)); }

template<typename Grid,typename Setup,typename Draw,typename Read,typename Poll,typename Bot,typename Decode,typename Encode>
int play_event_lan(Grid& grid,const std::filesystem::path& controller,const std::filesystem::path& capture,
    bool borderless,const RaceGraphics& graphics,unsigned seat,bool drop_in,const wchar_t* title,
    Setup setup,Draw draw,Read read,Poll poll,Bot bot,Decode decode,Encode encode,unsigned button_mask) {
    using Clock=std::chrono::steady_clock;
    using Input=decltype(bot(seat));
    constexpr unsigned substeps=8,bot_flag=0x8000;
    constexpr auto interval=std::chrono::nanoseconds(1'000'000'000LL*substeps/srf::FixedStepClock::frequency);
    const auto drivers=grid.pilots().size();
    unsigned tick=0;
    const auto apply=[&](std::istringstream& line) {
        std::array<unsigned,Grid::capacity> buttons{};
        std::array<int,Grid::capacity> axes{};
        for(unsigned i=0;i<drivers;++i) {
            if(!(line>>buttons[i]>>axes[i]) || (buttons[i]!=bot_flag &&
               (buttons[i]>button_mask || axes[i]<-32768 || axes[i]>32767)))
                throw std::runtime_error("Invalid event LAN control.");
        }
        std::string extra;
        if(line>>extra)throw std::runtime_error("Extra event LAN control.");
        for(unsigned sub=0;sub<substeps && !grid.finished();++sub) {
            std::array<Input,Grid::capacity> inputs{};
            for(unsigned i=0;i<drivers;++i)
                inputs[i]=buttons[i]==bot_flag?bot(i):decode(buttons[i],axes[i],sub==0);
            grid.step(inputs);
        }
        ++tick;
    };
    const auto parse=[&](const std::string& packet,bool history) {
        std::istringstream line(packet);
        std::string type;
        unsigned sequence;
        if(!(line>>type>>sequence) || sequence!=tick)throw std::runtime_error("Invalid event LAN sequence.");
        if(history && type=="SYNC")return false;
        if((type!="FRAME" && (history || type!="TAKE")) || grid.finished())throw std::runtime_error("Invalid event LAN frame.");
        apply(line);
        return true;
    };

    const bool interactive=capture.empty();
    struct ComScope {
        HRESULT hr=S_FALSE;
        bool initialized=false;
        ~ComScope(){if(initialized && SUCCEEDED(hr))CoUninitialize();}
    } com;
    controls.world=true;
    GameHost host;
    BootWindowInput keys;
    std::optional<GameScreen> screen;
    std::optional<FlightHud> hud;
    std::optional<Renderer> capture_renderer;
    std::unique_ptr<srf::Gamepad> controller_input;
    if(interactive) {
        SetProcessDPIAware();
        host.open(borderless,graphics);
        setup(*host.presenter);
        screen.emplace(host,title,boot_window_proc,&keys);
        hud.emplace();
        try {controller_input=std::make_unique<srf::Gamepad>(controller);}
        catch(const std::exception& e){std::clog<<"Event controller: "<<e.what()<<'\n';}
    }else {
        com.hr=CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED);
        com.initialized=true;
        check(com.hr,"Event capture COM initialization");
        capture_renderer.emplace(nullptr,nullptr,0,graphics);
        setup(*capture_renderer);
        hud.emplace();
    }
    const auto pump=[&] {
        MSG msg{};
        while(PeekMessageW(&msg,nullptr,0,0,PM_REMOVE)) {
            if(msg.message==WM_QUIT)return false;
            TranslateMessage(&msg);DispatchMessageW(&msg);
        }
        return !game_closing && !keys.escape;
    };
    std::string packet;
    if(drop_in) {
        std::cout<<"LOADED"<<std::endl;
        while(true) {
            if(!std::getline(std::cin,packet))throw std::runtime_error("Event LAN history interrupted.");
            if(!parse(packet,true))break;
            if(interactive && tick%64==0 && !pump()){std::cout<<"QUIT"<<std::endl;return 0;}
        }
    }
    const auto report_input=[&](Input input) {
        const auto [word,axes]=encode(input);
        std::cout<<"INPUT "<<tick<<' '<<word<<' '<<axes;
        for(unsigned i=1;i<drivers;++i)std::cout<<' '<<bot_flag;
        for(const auto& pilot:grid.pilots())std::cout<<' '<<pilot.next_gate()<<' '<<pilot.finished();
        std::cout<<' '<<grid.digest()<<std::endl;
    };
    auto next=Clock::now();
    bool sent=false,previous_back=false,pending_recover=false;
    int pending_side=0;
    packet.clear();
    const auto pipe=GetStdHandle(STD_INPUT_HANDLE);
    while(!grid.finished()) {
        if(!interactive) {
            report_input(bot(seat));
            if(!std::getline(std::cin,packet) || !parse(packet,false))throw std::runtime_error("Event LAN disconnected.");
            continue;
        }
        if(!pump()){std::cout<<"QUIT"<<std::endl;return 0;}
        const auto focused=game_focused(host.window);
        const auto pad=controller_input?poll(*controller_input,focused):srf::GamepadInput{};
        const bool back=focused && keys.key(VK_BACK);
        pending_recover|=focused && (pad.restart || (back && !previous_back));
        previous_back=back;
        auto input=focused?read(keys,pad):Input{};
        if(input.side_action || !focused)pending_side=input.side_action;
        if(!sent && Clock::now()>=next) {
            input.recover=std::exchange(pending_recover,false);
            input.side_action=std::exchange(pending_side,0);
            report_input(input);
            sent=true;
        }
        DWORD available=0;
        if(!PeekNamedPipe(pipe,nullptr,0,nullptr,&available,nullptr))throw std::runtime_error("Event LAN disconnected.");
        if(sent && available) {
            char bytes[128];
            DWORD size=0;
            if(!ReadFile(pipe,bytes,std::min<DWORD>(sizeof(bytes),available),&size,nullptr))throw std::runtime_error("Event LAN pipe failed.");
            packet.append(bytes,size);
            if(packet.size()>sizeof(bytes))throw std::runtime_error("Oversized event LAN frame.");
            if(packet.ends_with('\n')) {
                parse(packet,false);
                packet.clear();sent=false;
                next=std::max(next+interval,Clock::now());
            }
        }
        draw(*host.presenter,*hud,tick*substeps);
    }
    if(!interactive) {
        draw(*capture_renderer,*hud,tick*substeps);
        capture_renderer->screenshot(capture);
    }
    std::cout<<"FINISH "<<tick<<' '<<grid.winner();
    for(unsigned i=0;i<drivers;++i)std::cout<<' '<<grid.result(i);
    std::cout<<std::endl;
    return 0;
}

int play_flight_lan(const FlightOptions& options,const srf::flight::Course& course,
                    const std::filesystem::path& controller,const std::filesystem::path& capture,
                    bool borderless,const RaceGraphics& graphics,unsigned seat,bool drop_in) {
    using namespace srf::flight;
    Grid grid(course,options.drivers,options.speed,options.kill_goal,options.laps,options.difficulty,options.coop,options.coop_waves);
    const auto title=options.coop?L"Stunt Race FX — Dogfight Co-op LAN":options.kill_goal?L"Stunt Race FX — Caldera Dogfight LAN":L"Stunt Race FX — Caldera Run LAN";
    return play_event_lan(grid,controller,capture,borderless,graphics,seat,drop_in,title,
        [&](Renderer& renderer){renderer.set_flight_mesh(flight_art::island(course),race_banner_art::Theme::caldera);},
        [&](Renderer& renderer,FlightHud& hud,unsigned ticks) {
            draw_flight(renderer,course,grid.pilots()[seat],float(ticks)/Run::rate,&hud,false,false,0,&grid,seat);
        },
        [&](const BootWindowInput& keys,const srf::GamepadInput& pad){return read_flight_input(keys,pad,options.invert_pitch);},
        [&](srf::Gamepad& pad,bool focused){return pad.poll_flight(focused,options.right_stick);},
        [&](unsigned i){return grid.controls_for(i);},
        [](unsigned code,int axes,bool first) {
            const auto [turn,climb]=event_axes(axes);
            return Input{turn,climb,bool(code&1),bool(code&2),bool(code&4),first && bool(code&8),bool(code&16),bool(code&32),
                (code>>6)&3,event_side_direction(code>>8)};
        },
        [](Input input) {
            const auto word=unsigned(input.accelerate)|unsigned(input.brake)<<1|unsigned(input.boost)<<2|
                unsigned(input.recover)<<3|unsigned(input.fire)<<4|unsigned(input.maneuver)<<5|input.pace_reduction<<6|
                event_side_bits(input.side_action)<<8;
            return std::pair{word,event_axis(input.turn)*256+event_axis(input.climb)-32768};
        },1023);
}
