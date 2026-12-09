namespace {
struct WatercraftOptions {
    std::array<srf::watercraft::Model,srf::watercraft::Grid::capacity> models{};
    unsigned drivers=1;
    srf::EventSpeed speed{};
    bool validate{};
    std::wstring_view view=L"lagoon";
};

struct WatercraftCamera {
    srf::watercraft::ChaseCamera chase;
    std::chrono::steady_clock::time_point last=std::chrono::steady_clock::now();
    unsigned tick{},recoveries{};

    srf::watercraft::ChasePose view(const srf::watercraft::Grid& grid,unsigned seat,bool paused) {
        const auto now=std::chrono::steady_clock::now();
        const auto elapsed=std::chrono::duration<float>(now-last).count();
        last=now;
        const auto& run=grid.pilots()[seat];
        if(run.recoveries()!=recoveries || run.scene_ticks()<tick)chase.reset();
        tick=run.scene_ticks();recoveries=run.recoveries();
        const auto& ski=run.ski();
        const auto water=grid.water().sample(ski.position.x,ski.position.z,grid.seconds()).height;
        return chase.update(ski,water,paused?0.f:elapsed);
    }
};

srf::watercraft::Input read_watercraft_input(const BootWindowInput& keys,const srf::GamepadInput& pad) {
    const auto turn=float(keys.key('D') || keys.key(VK_RIGHT))-float(keys.key('A') || keys.key(VK_LEFT));
    const auto trim=float(keys.key('E'))-float(keys.key('Q'));
    const auto steer=turn!=0?turn:pad.look_x!=0?pad.look_x:float(bool(pad.requested&2))-float(bool(pad.requested&1));
    return {steer,float(keys.key('W') || keys.key(VK_UP) || (pad.requested&0x10)),
        keys.key('S') || keys.key(VK_DOWN) || (pad.requested&0x40),false,trim!=0?trim:pad.look_y};
}

void draw_watercraft(Renderer& renderer,const srf::watercraft::Course& course,const srf::watercraft::Grid& grid,
                     srf::watercraft::ChasePose camera,unsigned seat=0,FlightHud* hud=nullptr,bool ready=false,
                     bool paused=false,bool lan=false,float inspection=0) {
    using srf::watercraft::ChaseCamera;
    using srf::watercraft::Course;
    using srf::watercraft::Run;
    using srf::watercraft::Vec;
    using flight_art::Mesh;
    using flight_art::scale;
    const auto& run=grid.pilots()[seat];
    const auto& ski=run.ski();
    const auto seconds=grid.seconds();
    const auto& water=grid.water();
    Mesh objects;
    objects.reserve(14600);
    watercraft_art::ocean(objects,ski.position,water,seconds);
    for(const auto& ramp:Course::ramps)
        if(length(ramp.approach-ski.position)<220.f)watercraft_art::ramp(objects,ramp,water,seconds);
    if(length(Course::boat_center()-ski.position)<260.f)watercraft_art::fishing_boat(objects,water,seconds);
    for(unsigned i=run.next_gate();i<Course::gate_count && i<run.next_gate()+4;++i) {
        const auto& gate=course.gates[i];
        const Vec side{gate.direction.z,0,-gate.direction.x};
        for(float sign:{-1.f,1.f})
            watercraft_art::buoy(objects,gate.center+side*gate.half_width*sign,water,seconds,i,i==run.next_gate());
    }
    for(unsigned i=0;i<grid.pilots().size();++i) {
        const auto& rider=grid.pilots()[i];
        if(i!=seat && rider.finished())continue;
        watercraft_art::foam(objects,rider,water,seconds);
        if(rider.ski().submerged)watercraft_art::dive_wake(objects,rider.ski(),water,seconds);
        watercraft_art::ski_model(objects,rider,i);
    }
    if(const auto dolphin=srf::watercraft::dolphin_pose(course,run,water,seconds))
        watercraft_art::dolphin(objects,*dolphin,water,seconds);
    const Vec forward{std::sin(ski.yaw),0,std::cos(ski.yaw)};
    const auto yaw=camera.yaw+inspection;
    const Vec view{std::sin(yaw),0,std::cos(yaw)};
    const auto target=ski.position+view*1.8f;
    const auto rest_distance=inspection!=0?11.8f:8.6f;
    const auto behind=rest_distance*std::cos(ChaseCamera::driving_pitch);
    const auto eye=target-view*behind;
    const auto eye_height=std::max(camera.height+.92f-rest_distance*std::sin(ChaseCamera::driving_pitch),
        water.sample(eye.x,eye.z,seconds).height+.65f);
    // Compensate for the orbit transform so tilting the lens doesn't move the eye.
    const auto orbit=behind/std::cos(camera.pitch);
    controls.yaw=-yaw;
    controls.pitch=camera.pitch;
    controls.target_x=target.x*scale;controls.target_y=(eye_height+orbit*std::sin(camera.pitch))*scale;controls.target_z=target.z*scale;
    controls.distance=orbit*scale;controls.zoom=1.4f;
    renderer.set_race_phase(seconds*14.f);
    renderer.update_flight_mesh(objects);
    if(hud) {
        std::fill_n(hud->pixels,hud->rgba.size(),0);
        constexpr auto gold=RGB(255,215,104),white=RGB(242,247,241),blue=RGB(139,248,237),coral=RGB(255,145,128);
        const auto gate=std::min(Course::gate_count,run.next_gate()+1);
        hud->text(L"GATE "+std::to_wstring(gate)+L" / "+std::to_wstring(Course::gate_count),4,3,gate%2?coral:gold);
        hud->text(FlightHud::timer(run.time_ticks()),162,3,white);
        hud->text(std::to_wstring(std::lround(3.6f*std::hypot(ski.velocity.x,ski.velocity.z)))+L" KM/H",4,114,white);
        const bool race=grid.pilots().size()>1;
        if(race && !ready && !run.countdown())
            hud->text(L"POS "+std::to_wstring(grid.position(seat))+L" / "+std::to_wstring(grid.pilots().size()),4,17,blue);
        if(ready || paused || grid.finished() || run.finished() || run.countdown()) {
            SelectObject(hud->dc,hud->large);
            hud->text(ready?L"CORAL WAKE":paused?L"PAUSED":grid.finished()?L"RACE COMPLETE":run.finished()?L"FINISHED":
                std::to_wstring((run.countdown()+Run::rate-1)/Run::rate),0,44,gold,true);
            SelectObject(hud->dc,hud->font);
            if(ready) {
                hud->text(race?L"FOUR-RIDER RACE":run.model()==srf::watercraft::Model::switchback?L"SWITCHBACK TIME TRIAL":L"SKIMMER TIME TRIAL",0,65,white,true);
                hud->text(L"Q / E OR STICK FORWARD / BACK TO LEAN",0,80,blue,true);
                hud->text(L"ENTER / START  RIDE",0,95,blue,true);
            }else if(grid.finished()) {
                hud->text(run.finished()?L"FINAL TIME  "+FlightHud::timer(run.time_ticks()):L"TIME LIMIT REACHED",0,67,white,true);
                if(!lan)hud->text(L"R  RESTART     ESC / VIEW  EXIT",0,82,blue,true);
            }else if(run.finished()) {
                hud->text(L"WAITING FOR OTHER RIDERS",0,67,white,true);
            }else if(paused) {
                hud->text(L"ESC / START  RESUME",0,67,white,true);
                hud->text(L"R  RESTART     Q / VIEW  EXIT",0,82,blue,true);
            }
        }else {
            const auto delta=course.gates[run.next_gate()].center-ski.position;
            const auto side=delta.x*forward.z-delta.z*forward.x;
            const auto trick=run.trick_pose().kind;
            if(trick!=srf::watercraft::Trick::none) {
                using srf::watercraft::Trick;
                hud->text(trick==Trick::backflip?L"BACKFLIP":trick==Trick::dive?L"DIVE":L"BARREL ROLL",0,15,blue,true);
            }else if(dot(delta,forward)<std::abs(side)*.8f)
                hud->text(side<0?L"<  NEXT GATE":L"NEXT GATE  >",0,15,gold,true);
            else for(const auto& ramp:Course::ramps)if(ramp.gate==run.next_gate()) {
                const auto p=ramp.local(ski.position);
                if(p.z>-42 && p.z<ramp.length && std::abs(p.x)<13)
                    hud->text(L"RAMP  /  OPTIONAL SHORTCUT",0,15,gold,true);
            }
        }
        hud->present(renderer);
    }
    renderer.render();
}

int play_watercraft(const WatercraftOptions& options,const std::filesystem::path& controller,
                    const std::filesystem::path& screenshot,bool borderless,const RaceGraphics& graphics,int lan_seat,bool drop_in) {
    using namespace srf::watercraft;
    const Course course;
    Grid grid(course,std::span(options.models).first(options.drivers),options.speed);
    const auto& run=grid.pilots()[0];
    const auto bot=[&](unsigned i){return bot_input(course,grid.pilots()[i],i,&grid.water());};
    const auto advance=[&](Input local) {
        std::array<Input,Grid::capacity> inputs{local};
        for(unsigned i=1;i<options.drivers;++i)inputs[i]=bot(i);
        grid.step(inputs);
    };
    if(lan_seat>=0) {
        const auto seat=unsigned(lan_seat);
        WatercraftCamera camera;
        return play_event_lan(grid,controller,screenshot,borderless,graphics,seat,drop_in,L"Stunt Race FX — Coral Wake LAN",
            [](Renderer& renderer){renderer.set_flight_mesh(watercraft_art::atoll());},
            [&](Renderer& renderer,FlightHud& hud,unsigned){draw_watercraft(renderer,course,grid,camera.view(grid,seat,false),seat,&hud,false,false,true);},
            read_watercraft_input,[](srf::Gamepad& pad,bool focused){return pad.poll_watercraft(focused);},bot,
            [](unsigned code,int axes,bool first) {
                const auto [steer,trim]=event_axes(axes);
                return Input{steer,float(code>>2)/255,bool(code&1),first && bool(code&2),trim};
            },
            [](Input input) {
                const auto word=(unsigned(std::lround(input.throttle*255))<<2)|unsigned(input.brake)|unsigned(input.recover)<<1;
                return std::pair{word,event_axis(input.steer)*256+event_axis(input.trim)-32768};
            },1023);
    }
    if(options.validate || !screenshot.empty()) {
        const bool shortcut=options.view==L"boat" || options.view==L"beach";
        const auto arrived=[&] {
            if(options.validate)return grid.finished();
            const auto& p=run.ski().position;
            if(shortcut) {
                const auto& ramp=Course::ramps[options.view==L"boat"?0:1];
                const auto along=ramp.local(p).z-ramp.length;
                return run.next_gate()==ramp.gate && !run.ski().on_water && !run.ski().on_ramp && along>7.f && along<11.f;
            }
            if(options.view==L"dolphin") {
                const auto pose=dolphin_pose(course,run,grid.water(),grid.seconds());
                return pose && pose->position.y-grid.water().sample(pose->position.x,pose->position.z,grid.seconds()).height>2.42f;
            }
            if(options.view==L"waves") {
                const auto ahead=p+srf::flight::forward(run.ski().yaw,0)*12.f;
                return run.next_gate()==6 && grid.water().sample(ahead.x,ahead.z,grid.seconds()).swell>1.28f;
            }
            return run.next_gate()==1 && length(course.gates[1].center-p)<38.f;
        };
        ChaseCamera camera;
        auto view=camera.update(run.ski(),run.ski().position.y,0);
        while(!grid.finished() && !arrived()) {
            advance(bot_input(course,run,0,&grid.water(),shortcut));
            if(!options.validate) {
                const auto& p=run.ski().position;
                view=camera.update(run.ski(),grid.water().sample(p.x,p.z,grid.seconds()).height,1.f/Run::rate);
            }
        }
        if(!arrived() || std::ranges::any_of(grid.pilots(),[](const auto& rider){return rider.recoveries()!=0;}))
            throw std::runtime_error("Coral Wake did not complete its validation course.");
        if(options.validate) {
            if(!std::ranges::all_of(grid.pilots(),&Run::finished))
                throw std::runtime_error("A Coral Wake rider missed the finish.");
            std::cout<<"{\"watercraft_ready\":true,\"gates\":"<<run.next_gate()<<",\"riders\":"<<options.drivers
                     <<",\"ticks\":"<<run.time_ticks()<<"}\n";
            return 0;
        }
        struct ComScope {HRESULT hr=CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED);~ComScope(){if(SUCCEEDED(hr))CoUninitialize();}} com;
        check(com.hr,"Coral Wake capture COM initialization");
        controls.world=true;
        Renderer renderer(nullptr,nullptr,0,graphics);
        renderer.set_flight_mesh(watercraft_art::atoll());
        draw_watercraft(renderer,course,grid,view,0,nullptr,false,false,false,shortcut?.55f:0.f);
        renderer.screenshot(screenshot);
        return 0;
    }

    SetProcessDPIAware();
    controls.world=true;
    GameHost host;
    host.open(borderless,graphics);
    auto& renderer=*host.presenter;
    renderer.set_flight_mesh(watercraft_art::atoll());
    BootWindowInput keys;
    GameScreen screen(host,L"Stunt Race FX — Coral Wake",boot_window_proc,&keys);
    std::unique_ptr<srf::Gamepad> controller_input;
    try {controller_input=std::make_unique<srf::Gamepad>(controller);}
    catch(const std::exception& e){std::clog<<"Coral Wake controller: "<<e.what()<<'\n';}
    FlightHud hud;
    WatercraftCamera camera;
    srf::FixedStepClock clock;
    using Clock=std::chrono::steady_clock;
    auto last=Clock::now();
    bool ready=true,paused=false,previous_enter=false,previous_r=false,previous_back=false,pending_recover=false;
    while(!game_closing) {
        MSG msg{};
        while(PeekMessageW(&msg,nullptr,0,0,PM_REMOVE)) {
            if(msg.message==WM_QUIT)return 0;
            TranslateMessage(&msg);DispatchMessageW(&msg);
        }
        if(game_closing)return 0;
        const auto now=Clock::now();
        const auto elapsed=std::min(std::chrono::duration_cast<std::chrono::nanoseconds>(now-last),
                                    std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::milliseconds(65)));
        last=now;
        const auto focused=game_focused(host.window);
        const auto pad=controller_input?controller_input->poll_watercraft(focused):srf::GamepadInput{};
        const auto escape=std::exchange(keys.escape,false);
        const auto start=(keys.key(VK_RETURN) && !previous_enter) || pad.pause;
        const auto retry=keys.key('R') && !previous_r;
        const auto recover=(keys.key(VK_BACK) && !previous_back) || pad.restart;
        previous_enter=keys.key(VK_RETURN);previous_r=keys.key('R');previous_back=keys.key(VK_BACK);
        if(!focused || pad.disconnected) {
            paused=!ready && !grid.finished();
            pending_recover=false;
        }
        if(focused) {
            if(ready) {
                if(escape)return 0;
                if(start){ready=false;keys.suppress_held();}
            }else if(retry || (grid.finished() && start)) {
                grid.restart();camera.chase.reset();clock.reset();keys.suppress_held();paused=false;pending_recover=false;
            }else if(grid.finished()) {
                if(escape || recover || keys.key('Q'))return 0;
            }else if(paused) {
                if(keys.key('Q') || recover)return 0;
                if(start || escape){paused=false;keys.suppress_held();}
            }else if(escape || pad.pause) {
                paused=true;pending_recover=false;
            }else if(recover && !run.countdown())pending_recover=true;
        }
        if(focused && !ready && !paused && !grid.finished()) {
            auto input=read_watercraft_input(keys,pad);
            clock.accumulate(elapsed);
            clock.run([&](auto){input.recover=std::exchange(pending_recover,false);advance(input);});
        }
        draw_watercraft(renderer,course,grid,camera.view(grid,0,paused),0,&hud,ready,paused);
    }
    return 0;
}
}
