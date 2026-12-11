namespace {
struct WatercraftOptions {
    std::array<srf::watercraft::Model,srf::watercraft::Grid::capacity> models{};
    unsigned drivers=1;
    unsigned laps=3;
    srf::EventSpeed speed{};
    bool validate{};
    std::wstring_view view=L"lagoon";
    std::filesystem::path lap_records;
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
        const auto ski=run.camera_ski();
        const auto water=grid.water().sample(ski.position.x,ski.position.z,grid.seconds()).height;
        return chase.update(ski,water,paused?0.f:elapsed);
    }
};

srf::watercraft::Input read_watercraft_input(const BootWindowInput& keys,const srf::GamepadInput& pad) {
    const auto turn=float(keys.key('D') || keys.key(VK_RIGHT))-float(keys.key('A') || keys.key(VK_LEFT));
    const auto trim=float(keys.key('E'))-float(keys.key('Q'));
    const auto handstand_direction=int(keys.key(VK_DOWN))-int(keys.key(VK_UP));
    const auto steer=turn!=0?turn:pad.look_x!=0?pad.look_x:float(bool(pad.requested&2))-float(bool(pad.requested&1));
    return {steer,float(keys.key('W') || keys.key(VK_UP) || (pad.requested&0x10)),
        keys.key('S') || keys.key(VK_DOWN) || (pad.requested&0x40),false,trim!=0?trim:pad.look_y,true,handstand_direction,event_side_input(keys,pad)};
}

void draw_watercraft(Renderer& renderer,const srf::watercraft::Course& course,const srf::watercraft::Grid& grid,
                     srf::watercraft::ChasePose camera,unsigned seat=0,FlightHud* hud=nullptr,bool ready=false,
                     bool paused=false,bool lan=false,float inspection=0,const srf::watercraft::Grid* result_grid=nullptr) {
    using srf::watercraft::ChaseCamera;
    using srf::watercraft::Course;
    using srf::watercraft::Run;
    using srf::watercraft::Vec;
    using flight_art::Mesh;
    using flight_art::scale;
    const auto& run=grid.pilots()[seat];
    const auto ski=run.camera_ski();
    const auto seconds=grid.seconds();
    const auto& water=grid.water();
    Mesh objects;
    objects.reserve(14600);
    watercraft_art::ocean(objects,ski.position,water,seconds);
    for(const auto& ramp:Course::ramps)
        if(length(ramp.approach-ski.position)<220.f)watercraft_art::ramp(objects,ramp,water,seconds);
    if(length(Course::boat_center()-ski.position)<260.f)watercraft_art::fishing_boat(objects,water,seconds);
    if(length(Course::whirlpool-ski.position)<220.f)watercraft_art::whirlpool(objects,water,seconds);
    if(length(course.start_finish().center-ski.position)<190.f)
        watercraft_art::water_start_finish(objects,course.start_finish(),water,seconds,
            !run.started() || run.next_gate()>=Course::finish_gate);
    for(unsigned offset=0;!run.finished() && offset<4;++offset) {
        if(run.lap()==run.laps() && run.next_gate()+offset>=Course::gate_count)break;
        const auto i=(run.next_gate()+offset)%Course::gate_count;
        if(i==Course::finish_gate)continue;
        const auto& gate=course.gates[i];
        const Vec side{gate.direction.z,0,-gate.direction.x};
        for(float sign:{-1.f,1.f})
            watercraft_art::buoy(objects,gate.center+side*(i==Course::arch_gate?15.7f:gate.half_width)*sign,
                water,seconds,i,offset==0);
    }
    for(unsigned i=0;i<grid.pilots().size();++i) {
        const auto& rider=grid.pilots()[i];
        if(i!=seat && rider.finished())continue;
        watercraft_art::foam(objects,rider,water,seconds);
        if(rider.ski().submerged)watercraft_art::dive_wake(objects,rider.ski(),water,seconds);
        if(rider.visible())watercraft_art::ski_model(objects,rider,i);
        if(rider.swim_ticks())watercraft_art::swimmer(objects,rider,i);
    }
    if(const auto dolphin=srf::watercraft::dolphin_pose(course,run,water,seconds))
        watercraft_art::dolphin(objects,*dolphin,water,seconds);
    const Vec forward{std::sin(ski.yaw),0,std::cos(ski.yaw)};
    const auto yaw=camera.yaw+inspection;
    const Vec view{std::sin(yaw),0,std::cos(yaw)};
    const auto target=ski.position+view*1.8f;
    const auto rest_distance=inspection>.6f?6.9f:inspection!=0?11.8f:8.6f;
    const auto behind=rest_distance*std::cos(ChaseCamera::driving_pitch);
    const auto eye=target-view*behind;
    const auto surface_height=std::max(water.sample(eye.x,eye.z,seconds).height,srf::watercraft::land_height(eye.x,eye.z));
    const auto eye_height=std::max(camera.height+.92f-rest_distance*std::sin(ChaseCamera::driving_pitch),surface_height+.65f);
    // Compensate for the orbit transform so tilting the lens doesn't move the eye.
    const auto arch_look=run.next_gate()==Course::arch_gate && !run.swim_ticks()?
        .12f*std::clamp((155.f-length(Course::arch_center()-ski.position))/85.f,0.f,1.f):0.f;
    const auto& line=course.start_finish();
    const auto approach=run.started()?0.f:std::clamp(dot(line.center-ski.position,line.direction)/11.f,0.f,1.f);
    // Frame the banner on the grid, then ease back to the chase view by the line.
    const auto framing=approach*approach*(3-2*approach);
    const auto pitch=camera.pitch+arch_look+.20f*framing;
    const auto orbit=behind/std::cos(pitch);
    controls.yaw=-yaw;
    controls.pitch=pitch;
    controls.target_x=target.x*scale;controls.target_y=(eye_height+orbit*std::sin(pitch))*scale;controls.target_z=target.z*scale;
    controls.distance=orbit*scale;controls.zoom=1.4f-.26f*framing;
    renderer.set_race_phase(seconds*14.f);
    renderer.update_flight_mesh(objects);
    if(hud) {
        const auto& results=result_grid?*result_grid:grid;
        const auto& run=results.pilots()[seat];
        std::fill_n(hud->pixels,hud->rgba.size(),0);
        constexpr auto gold=RGB(255,215,104),white=RGB(242,247,241),blue=RGB(139,248,237),coral=RGB(255,145,128);
        const auto gate=std::min(Course::gate_count,run.next_gate()+1);
        const auto marker=!run.started()?L"START LINE":run.next_gate()==Course::finish_gate?
            (run.lap()==run.laps()?L"FINISH LINE":L"LAP LINE"):L"GATE "+std::to_wstring(gate)+L" / "+std::to_wstring(Course::gate_count);
        hud->text(marker,4,3,gate%2?coral:gold);
        hud->text(L"LAP "+std::to_wstring(run.lap())+(run.time_trial()?L"":L" / "+std::to_wstring(run.laps())),0,3,blue,true);
        auto ticks=run.time_ticks();
        if(run.time_trial()) {
            ticks=run.started()?run.lap_timer().elapsed(ticks):0;
            hud->lap_times(run.lap_timer(),white);
            if(run.lap_timer().completed()) {
                hud->text(L"LAST SCORE "+std::to_wstring(run.last_lap_score()),4,39,blue);
                hud->text(L"BEST SCORE "+std::to_wstring(run.best_lap_score()),133,39,blue);
            }
        }
        hud->text(FlightHud::timer(ticks),162,3,white);
        if(!run.swim_ticks()) {
            hud->text(std::to_wstring(std::lround(3.6f*std::hypot(ski.velocity.x,ski.velocity.z)))+L" KM/H",4,114,white);
            hud->text(L"TRICK SCORE "+std::to_wstring(run.time_trial()?run.lap_score():run.score()),115,114,gold);
        }
        const bool race=grid.pilots().size()>1;
        if(race && !ready && !run.countdown())
            hud->text(L"POS "+std::to_wstring(results.position(seat))+L" / "+std::to_wstring(results.pilots().size()),4,17,blue);
        if(ready || paused || results.finished() || run.finished() || run.countdown()) {
            SelectObject(hud->dc,hud->large);
            hud->text(ready?L"CORAL WAKE":paused?L"PAUSED":results.finished()?L"RACE COMPLETE":run.finished()?L"FINISHED":
                std::to_wstring((run.countdown()+Run::rate-1)/Run::rate),0,44,gold,true);
            SelectObject(hud->dc,hud->font);
            if(ready) {
                hud->text(race?std::to_wstring(run.laps())+L"-LAP RACE":run.model()==srf::watercraft::Model::switchback?L"SWITCHBACK TIME TRIAL":L"SKIMMER TIME TRIAL",0,65,white,true);
                hud->text(L"Q / E OR STICK FORWARD / BACK TO LEAN",0,80,blue,true);
                hud->text(L"LB / RB OR Z / X TO PUNCH",0,94,blue,true);
                hud->text(L"ENTER / START  RIDE",0,108,blue,true);
            }else if(results.finished()) {
                hud->text(run.finished()?L"FINAL TIME  "+FlightHud::timer(run.time_ticks()):L"TIME LIMIT REACHED",0,67,white,true);
                if(!lan)hud->text(L"R  RESTART     ESC / VIEW  EXIT",0,82,blue,true);
            }else if(run.finished()) {
                hud->text(L"WAITING FOR OTHER RIDERS",0,67,white,true);
            }else if(paused) {
                hud->text(L"ESC / START  RESUME",0,67,white,true);
                hud->text(L"R  RESTART     Q / VIEW  EXIT",0,82,blue,true);
            }
        }else if(run.stranded_ticks()) {
            const auto remaining=(run.stranded_ticks()+Run::rate-1)/Run::rate;
            hud->text(L"STEEP BANK  /  RESET IN "+std::to_wstring(remaining),0,49,gold,true);
        }else if(run.swim_ticks()) {
            const auto delta=run.ski().position-ski.position;
            const auto side=delta.x*forward.z-delta.z*forward.x;
            SelectObject(hud->dc,hud->large);
            hud->text(L"WIPEOUT",0,20,coral,true);
            SelectObject(hud->dc,hud->font);
            hud->text(side<-1.f?L"<  SWIM TO YOUR SKI":side>1.f?L"SWIM TO YOUR SKI  >":L"SWIM TO YOUR SKI",0,45,white,true);
            const auto remaining=(Run::swim_limit-run.swim_ticks()+Run::rate)/Run::rate;
            hud->text(L"WASD / STICK + RT   ·   RESPAWN "+std::to_wstring(remaining),0,110,blue,true);
        }else {
            const auto& target_gate=run.started()?course.gates[run.next_gate()]:course.start_finish();
            const auto delta=target_gate.center-ski.position;
            const auto side=delta.x*forward.z-delta.z*forward.x;
            const auto trick=run.trick_pose().kind;
            if(run.missed_checkpoint()) {
                hud->missed_marker(target_gate.center-ski.position,yaw,run.scene_ticks(),L"MISSED BUOYS");
            }else if(run.handstand_ticks()) {
                hud->text((run.handstand_wobble()>0?L"RELEASE!  +":L"HANDSTAND  +")+std::to_wstring(run.handstand_points()),0,15,gold,true);
            }else if(ski.on_land) {
                hud->text(L"ROCK BACK AND FORTH",0,15,gold,true);
            }else if(trick!=srf::watercraft::Trick::none) {
                using srf::watercraft::Trick;
                hud->text(trick==Trick::backflip?L"BACKFLIP":trick==Trick::dive?L"DIVE":L"BARREL ROLL",0,15,blue,true);
            }else if(run.last_score()) {
                const auto chain=run.last_chain();
                hud->text(L"+"+std::to_wstring(run.last_score())+(chain>1?L"  ·  "+std::to_wstring(chain)+L"-TRICK COMBO":L""),0,15,gold,true);
            }else if(dot(delta,forward)<std::abs(side)*.8f)
                hud->text(side<0?L"<  NEXT GATE":L"NEXT GATE  >",0,15,gold,true);
            else if(run.next_gate()==Course::arch_gate)hud->text(L"JUMP THROUGH THE ROCK ARCH",0,15,gold,true);
            else if(run.next_gate()==Course::whirlpool_gate)hud->text(L"KEEP OUTSIDE THE WHIRLPOOL",0,15,gold,true);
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
    Grid grid(course,std::span(options.models).first(options.drivers),options.speed,options.laps);
    const auto& run=grid.pilots()[0];
    const auto bot=[&](unsigned i){return bot_input(course,grid.pilots()[i],i,&grid.water());};
    const auto advance=[&](Input local) {
        const auto completed=run.lap_timer().completed();
        std::array<Input,Grid::capacity> inputs{local};
        for(unsigned i=1;i<options.drivers;++i)inputs[i]=bot(i);
        grid.step(inputs);
        if(run.time_trial() && !options.lap_records.empty() && run.lap_timer().completed()!=completed) {
            std::ofstream records(options.lap_records,std::ios::app);
            records<<unsigned(run.model())<<'\t'<<unsigned(options.speed)<<'\t'
                   <<run.lap_timer().last()<<'\t'<<run.last_lap_score()<<'\n';
        }
    };
    if(lan_seat>=0) {
        const auto seat=unsigned(lan_seat);
        WatercraftCamera camera;
        return play_event_lan(grid,controller,screenshot,borderless,graphics,seat,drop_in,L"Stunt Race FX — Coral Wake LAN",
            [](Renderer& renderer){renderer.set_flight_mesh(watercraft_art::atoll(),race_banner_art::Theme::coral);},
            [&](Renderer& renderer,FlightHud& hud,unsigned){draw_watercraft(renderer,course,grid,camera.view(grid,seat,false),seat,&hud,false,false,true);},
            read_watercraft_input,[](srf::Gamepad& pad,bool focused){return pad.poll_watercraft(focused);},bot,
            [](unsigned code,int axes,bool first) {
                const auto [steer,trim]=event_axes(axes);
                const auto gesture=(code>>10)&3;
                return Input{steer,float((code>>2)&255)/255,bool(code&1),first && bool(code&2),trim,true,
                    int(gesture==1)-int(gesture==2),event_side_direction(code>>12)};
            },
            [](Input input) {
                const auto gesture=input.handstand_direction>0?1u:input.handstand_direction<0?2u:0u;
                const auto word=event_side_bits(input.side_action)<<12|gesture<<10|(unsigned(std::lround(input.throttle*255))<<2)|
                    unsigned(input.brake)|unsigned(input.recover)<<1;
                return std::pair{word,event_axis(input.steer)*256+event_axis(input.trim)-32768};
            },16383);
    }
    if(options.validate || !screenshot.empty()) {
        const bool shortcut=options.view==L"boat" || options.view==L"beach";
        const bool inspect_wipeout=options.view==L"wipeout";
        const bool inspect_handstand=!options.validate && options.view==L"handstand";
        const bool inspect_wobble=!options.validate && options.view==L"handstand-warning";
        const bool inspect_miss=!options.validate && options.view==L"missed-buoys";
        const bool inspect_finish=!options.validate && options.view==L"finish-camera";
        const bool inspect_punch=!options.validate && options.view==L"punch";
        const auto arrived=[&] {
            if(options.validate)return run.time_trial()?run.lap_timer().completed()==2:grid.finished();
            const auto& p=run.ski().position;
            if(options.view==L"start-line")return !run.countdown() && !run.started();
            if(options.view==L"finish-line")
                return run.next_gate()==Course::finish_gate && length(p-course.start_finish().center)<30.f;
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
            if(options.view==L"arch")
                return run.next_gate()==Course::arch_gate && length(p-Course::arch_center())<74.f;
            if(options.view==L"whirlpool")
                return run.next_gate()==Course::whirlpool_gate && length(p-Course::whirlpool)<81.f;
            if(inspect_wipeout)return run.swim_ticks()>=18;
            if(inspect_handstand)return run.handstand_ticks()>=Run::rate*3/4;
            if(inspect_wobble)return run.handstand_ticks()>=Run::handstand_warning+Run::rate/2;
            if(inspect_miss)return run.missed_checkpoint();
            if(inspect_finish)return run.finished();
            if(inspect_punch)return run.punch_pose()>.98f;
            return run.next_gate()==1 && length(course.gates[1].center-p)<38.f;
        };
        ChaseCamera camera;
        auto view=camera.update(run.ski(),run.ski().position.y,0);
        unsigned gesture=0;
        while(run.scene_ticks()<Run::rate*100*std::max(3u,options.laps) && !grid.finished() && !arrived()) {
            auto input=bot_input(course,run,0,&grid.water(),shortcut);
            if(inspect_wipeout && !run.swim_ticks() && (gesture || (run.next_gate()==Course::arch_gate &&
                !run.ski().on_water && !run.ski().on_ramp &&
                Course::ramps[2].local(run.ski().position).z>Course::ramps[2].length+1))) {
                const auto wait=Run::rate/5;
                input={0,1,false,false,gesture<wait?0.f:gesture==wait?-1.f:1.f};
                ++gesture;
            }else if(inspect_wipeout && run.swim_ticks())input={};
            if(inspect_handstand || inspect_wobble)input={inspect_handstand?.46f:0.f,0,false,false,
                run.countdown()?0.f:gesture++==0?1.f:-1.f};
            if(inspect_punch)input.side_action=run.started() && (run.scene_ticks()/Run::rate)%2==0?1:0;
            if(inspect_miss) {
                const auto& gate=course.start_finish();
                const Vec side{gate.direction.z,0,-gate.direction.x};
                const auto& ski=run.ski();
                const auto passed=dot(ski.position-gate.center,gate.direction)>=0;
                const auto target=gate.center+side*33.f+gate.direction*(passed?85.f:2.f);
                const auto delta=target-ski.position;
                const auto turn=std::remainder(std::atan2(delta.x,delta.z)-ski.yaw,2*std::numbers::pi_v<float>);
                input={std::clamp(turn*4.f,-1.f,1.f),std::abs(turn)<.4f?1.f:0.f};
            }
            advance(input);
            if(!options.validate) {
                const auto subject=run.camera_ski();
                const auto& p=subject.position;
                view=camera.update(subject,grid.water().sample(p.x,p.z,grid.seconds()).height,1.f/Run::rate);
            }
        }
        if(!arrived() || (!inspect_wipeout && std::ranges::any_of(grid.pilots(),[](const auto& rider){
            return rider.recoveries()!=0 || rider.wipeouts()!=0;
        })))
            throw std::runtime_error("Coral Wake did not complete its validation course.");
        if(options.validate) {
            if(!run.time_trial() && !std::ranges::all_of(grid.pilots(),&Run::finished))
                throw std::runtime_error("A Coral Wake rider missed the finish.");
            std::cout<<"{\"watercraft_ready\":true,\"gates\":"<<Course::gate_count<<",\"riders\":"<<options.drivers
                     <<",\"laps\":"<<run.lap_timer().completed()<<",\"ticks\":"<<run.time_ticks()<<"}\n";
            return 0;
        }
        struct ComScope {HRESULT hr=CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED);~ComScope(){if(SUCCEEDED(hr))CoUninitialize();}} com;
        check(com.hr,"Coral Wake capture COM initialization");
        controls.world=true;
        Renderer renderer(nullptr,nullptr,0,graphics);
        renderer.set_flight_mesh(watercraft_art::atoll(),race_banner_art::Theme::coral);
        FlightHud hud;
        if(inspect_finish) {
            auto coast=grid;
            coast.resume_for_finish_camera(0);
            for(unsigned tick=0;tick<Run::rate*2;++tick)coast.coast_finish(0);
            const auto& moving=coast.pilots().front().ski();
            if(length(moving.position-run.ski().position)<20.f)throw std::runtime_error("The finish rider did not coast.");
            view=camera.update(moving,coast.water().sample(moving.position.x,moving.position.z,coast.seconds()).height,.1f);
            view.yaw+=.84f;
            view.pitch=-.34f;
            draw_watercraft(renderer,course,coast,view,0,&hud,false,false,false,0,&grid);
        }else draw_watercraft(renderer,course,grid,view,0,inspect_wipeout || inspect_handstand || inspect_wobble || inspect_miss?&hud:nullptr,false,false,false,
            inspect_handstand || inspect_wobble || inspect_punch?.65f:shortcut?.55f:inspect_wipeout?.42f:0.f);
        renderer.screenshot(screenshot);
        return 0;
    }

    SetProcessDPIAware();
    controls.world=true;
    GameHost host;
    host.open(borderless,graphics);
    PauseMenu pause_menu(host,PauseMenu::Layout::style_row);
    const auto bind=[&]{host.presenter->set_flight_mesh(watercraft_art::atoll(),race_banner_art::Theme::coral);};
    bind();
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
    std::optional<Grid> coaster;
    srf::FixedStepClock finish_clock;
    float finish_time=0;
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
                coaster.reset();finish_clock.reset();finish_time=0;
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
        if(!run.time_trial() && (grid.finished() || run.finished())) {
            if(!coaster) {coaster.emplace(grid);coaster->resume_for_finish_camera(0);}
            if(focused) {
                finish_time+=std::chrono::duration<float>(elapsed).count();
                finish_clock.accumulate(elapsed);
                finish_clock.run([&](auto){coaster->coast_finish(0);});
            }
        }
        const auto& visual=coaster?*coaster:grid;
        auto view=camera.view(visual,0,paused);
        if(coaster) {
            view.yaw+=finish_time*.42f;
            view.pitch=-.34f;
        }
        if(pause_menu.update(paused,focused,controller_input.get()))bind();
        draw_watercraft(*host.presenter,course,visual,view,0,&hud,ready,paused,false,0,coaster?&grid:nullptr);
    }
    return 0;
}
}
