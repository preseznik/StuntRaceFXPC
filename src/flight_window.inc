namespace {
struct FlightOptions {
    bool right_stick{},invert_pitch{},validate{};
    unsigned drivers=1;
    srf::EventSpeed speed{};
    std::wstring_view view=L"lagoon";
};

struct FlightHud {
    HDC dc=CreateCompatibleDC(nullptr);
    HBITMAP image{};
    HFONT font{},large{};
    HGDIOBJ old_image{},old_font{};
    std::uint32_t* pixels{};
    std::array<std::uint32_t,208*128> rgba{};
    FlightHud() {
        BITMAPINFO info{};
        info.bmiHeader.biSize=sizeof(BITMAPINFOHEADER);
        info.bmiHeader.biWidth=208;info.bmiHeader.biHeight=-128;
        info.bmiHeader.biPlanes=1;info.bmiHeader.biBitCount=32;
        image=CreateDIBSection(dc,&info,DIB_RGB_COLORS,reinterpret_cast<void**>(&pixels),nullptr,0);
        font=CreateFontW(-9,0,0,0,FW_BOLD,FALSE,FALSE,FALSE,DEFAULT_CHARSET,0,0,NONANTIALIASED_QUALITY,0,L"Segoe UI");
        large=CreateFontW(-17,0,0,0,FW_HEAVY,FALSE,FALSE,FALSE,DEFAULT_CHARSET,0,0,NONANTIALIASED_QUALITY,0,L"Segoe UI");
        if(!dc || !image || !font || !large)throw std::runtime_error("Cannot initialize the flight HUD.");
        old_image=SelectObject(dc,image);old_font=SelectObject(dc,font);SetBkMode(dc,TRANSPARENT);
    }
    ~FlightHud() {
        SelectObject(dc,old_font);SelectObject(dc,old_image);
        DeleteObject(font);DeleteObject(large);DeleteObject(image);DeleteDC(dc);
    }
    void text(std::wstring_view text,int x,int y,COLORREF color,bool centered=false) {
        const auto format=(centered?DT_CENTER:DT_LEFT)|DT_SINGLELINE|DT_NOPREFIX;
        RECT area{x,y,x+208,y+22};
        auto shadow=area;OffsetRect(&shadow,1,1);
        SetTextColor(dc,RGB(12,21,31));DrawTextW(dc,text.data(),int(text.size()),&shadow,format);
        SetTextColor(dc,color);DrawTextW(dc,text.data(),int(text.size()),&area,format);
    }
    static std::wstring timer(std::uint64_t ticks) {
        const auto cs=ticks*100/srf::flight::Run::rate;
        std::wostringstream s;
        s<<std::setfill(L'0')<<std::setw(2)<<cs/6000<<L":"<<std::setw(2)<<(cs/100)%60<<L"."<<std::setw(2)<<cs%100;
        return s.str();
    }
    void draw(Renderer& renderer,const srf::flight::Course& course,const srf::flight::Run& run,
              bool paused,bool ready,float recovery_notice,const srf::flight::Grid* grid,unsigned seat) {
        using namespace srf::flight;
        std::fill_n(pixels,rgba.size(),0);
        constexpr auto gold=RGB(255,215,104),white=RGB(242,247,241),blue=RGB(127,239,243),pink=RGB(250,142,237);
        const auto& craft=run.craft();
        const unsigned gate=std::min(Course::gate_count,run.next_gate()+1);
        text(L"RING "+std::to_wstring(gate)+L" / "+std::to_wstring(Course::gate_count),4,3,gold);
        text(timer(run.time_ticks()),162,3,white);
        const auto next=run.next_gate();
        const auto leg=next<=Course::village_gate?L"FISHING VILLAGE":
            next<=Course::carrier_gate+2?L"CARRIER PASS":next<=Course::tunnel_out?L"LAVA TUBE":
            next<=Course::lake_gate?L"WATERFALL LAKE":L"VOLCANO FINALE";
        text(leg,0,3,blue,true);
        text(std::to_wstring(std::lround(craft.speed*3.6f))+L" KM/H",4,114,white);
        text(std::to_wstring(int(craft.position.y))+L" M",79,114,blue);
        text(L"BOOST "+std::to_wstring(int(craft.boost_charge*100))+L"%",149,114,run.refill_notice()?pink:blue);
        const auto finished=grid?grid->finished():run.finished();
        if(grid && !ready && !run.countdown())
            text(L"POS "+std::to_wstring(grid->position(seat))+L" / "+std::to_wstring(grid->pilots().size()),4,17,blue);
        if(paused || finished || run.finished() || run.countdown() || ready) {
            SelectObject(dc,large);
            if(finished)text(L"RUN COMPLETE",0,46,gold,true);
            else if(run.finished())text(L"FINISHED",0,46,gold,true);
            else if(paused)text(L"PAUSED",0,44,gold,true);
            else if(ready)text(L"CALDERA RUN",0,45,gold,true);
            else text(std::to_wstring((run.countdown()+Run::rate-1)/Run::rate),0,49,gold,true);
            SelectObject(dc,font);
            if(finished) {
                text(run.finished()?L"FINAL TIME  "+timer(run.time_ticks()):L"RESULTS CLOSED",0,68,white,true);
                text(L"R / START  RETRY     ESC / VIEW  EXIT",0,82,blue,true);
            }else if(run.finished()) {
                text(L"WAITING FOR OTHER PILOTS",0,68,white,true);
            }else if(paused) {
                text(L"ESC / START  RESUME",0,67,white,true);
                text(L"R  RESTART     Q / VIEW  EXIT",0,82,blue,true);
            }else if(ready) {
                text(grid?L"TERN-7 AIR RACE":L"TERN-7 TIME TRIAL",0,68,white,true);
                text(L"ENTER / START  FLY",0,84,blue,true);
            }
        }else {
            const auto travel=forward(craft.yaw,craft.pitch);
            const auto side=unit(cross(Vec{0,1,0},travel));
            const auto d=unit(course.gates[run.next_gate()].center-craft.position);
            if(recovery_notice>0)text(L"CHECKPOINT RESET   +3 SEC",0,17,gold,true);
            else if(run.slowed())text(L"LASER HIT",0,17,pink,true);
            else if(run.refill_notice())text(L"BOOST REFILLED",0,17,pink,true);
            else if(dot(d,travel)<.1f || std::abs(dot(d,side))>.55f) {
                text(dot(d,side)<0?L"<  NEXT RING":L"NEXT RING  >",0,17,gold,true);
            }
        }
        present(renderer);
    }
    void present(Renderer& renderer) {
        GdiFlush();
        for(std::size_t i=0;i<rgba.size();++i) {
            const auto bgr=pixels[i]&0xffffff;
            rgba[i]=bgr?(0xff000000u|((bgr&0xff)<<16)|(bgr&0xff00)|((bgr>>16)&0xff)):0;
        }
        renderer.set_bonus_overlay(rgba,15,1,0,{});
    }
};

srf::flight::Input read_flight_input(const BootWindowInput& keys,const srf::GamepadInput& pad,bool invert) {
    const auto turn=float(keys.key('D'))-float(keys.key('A'));
    const auto climb=float(keys.key('W'))-float(keys.key('S'));
    return {turn!=0?turn:pad.look_x,climb!=0?climb:pad.look_y*(invert?-1.f:1.f),
            keys.key(VK_UP) || (pad.requested&0x10),keys.key(VK_DOWN) || (pad.requested&0x40),
            keys.key(VK_SPACE) || (pad.requested&0x400),false,keys.key('F') || pad.flight_fire};
}

void draw_flight(Renderer& renderer,const srf::flight::Course& course,const srf::flight::Run& run,
                 float time,FlightHud* hud=nullptr,bool paused=false,bool ready=false,float recovery_notice=0,
                 const srf::flight::Grid* grid=nullptr,unsigned seat=0,bool inspect_outlet=false) {
    using namespace srf::flight;
    using namespace flight_art;
    const auto& craft=run.craft();
    Mesh objects;
    objects.reserve(4600);
    const auto flash=.5f+.5f*std::sin(time*6);
    const auto visible_gates=std::min(Course::gate_count,run.next_gate()+5);
    for(unsigned i=run.next_gate();i<visible_gates;++i) {
        const auto& gate=course.gates[i];
        const auto active=i==run.next_gate();
        ring(objects,gate.center,gate.direction,gate.radius,active?9.f:6.f,
             active?tint(rgb(0xffbe55),.83f+.17f*flash):rgb(0x55c5cc),active?rgb(0xffeb9c):rgb(0x307583));
    }
    for(std::size_t i=0;i<Course::boost_pickups.size();++i)
        if(run.pickup_active(i) && length(Course::boost_pickups[i]-craft.position)<900.f)
            boost_pickup(objects,Course::boost_pickups[i],time);
    const auto draw_pilot=[&](const Run& pilot,unsigned livery) {
        if(!pilot.finished())for(const auto& pulse:pilot.pulses())if(pulse.ticks_left)laser_pulse(objects,pulse);
        for(const auto& impact:pilot.impacts())if(impact.ticks_left)energy_splash(objects,impact);
        jet(objects,pilot.craft(),livery);
    };
    if(grid) {
        for(unsigned i=0;i<grid->pilots().size();++i)
            if(i==seat || !grid->pilots()[i].finished())draw_pilot(grid->pilots()[i],i);
    }else draw_pilot(run,0);
    eruption(objects,course,time);
    animate_waterfall(objects,time);
    const auto aim=forward(craft.yaw,craft.pitch);
    const auto with_target=craft.position+aim*17.f+Vec{0,4,0};
    controls.yaw=-craft.yaw;
    controls.pitch=craft.pitch*.72f-.15f;
    controls.target_x=with_target.x*scale;controls.target_y=with_target.y*scale;controls.target_z=with_target.z*scale;
    const auto camera_forward=forward(craft.yaw,controls.pitch);
    const auto boost_view=std::clamp((craft.speed-122.f)/136.f,0.f,1.f);
    const auto chase_distance=58+5*boost_view;
    const auto distance=course.blocked(with_target-camera_forward*chase_distance,1)?31.f:chase_distance;
    controls.distance=distance*scale;controls.zoom=1.48f-.17f*boost_view;
    if(inspect_outlet) {
        const auto target=Course::outlet+Vec{0,26,0};
        const auto sight=target-Vec{744,274,787};
        controls.yaw=-std::atan2(sight.x,sight.z);
        controls.pitch=std::atan2(sight.y,std::hypot(sight.x,sight.z));
        controls.target_x=target.x*scale;controls.target_y=target.y*scale;controls.target_z=target.z*scale;
        controls.distance=length(sight)*scale;controls.zoom=1.26f;
    }
    renderer.set_race_phase(time*14.f);
    renderer.update_flight_mesh(objects);
    if(hud)hud->draw(renderer,course,run,paused,ready,recovery_notice,grid,seat);
    renderer.render();
}

#include "flight_lan.inc"

int play_flight(const FlightOptions& options,const std::filesystem::path& controller,
                const std::filesystem::path& screenshot,bool borderless,const RaceGraphics& graphics,int lan_seat,bool drop_in) {
    using namespace srf::flight;
    const Course course;
    if(options.validate && options.drivers>1) {
        Grid checks(course,options.drivers,options.speed);
        while(!checks.finished()) {
            std::array<Input,Grid::capacity> inputs{};
            for(unsigned i=0;i<options.drivers;++i)inputs[i]=bot_input(course,checks.pilots()[i],i);
            checks.step(inputs);
        }
        if(!std::ranges::all_of(checks.pilots(),&Run::finished))throw std::runtime_error("A flight bot missed the finish.");
        std::cout<<"{\"flight_grid\":"<<options.drivers<<",\"rings\":"<<Course::gate_count<<"}\n";
        return 0;
    }
    if(lan_seat>=0)return play_flight_lan(options,course,controller,screenshot,borderless,graphics,unsigned(lan_seat),drop_in);
    Run solo(course,0,1,options.speed);
    std::optional<Grid> grid;
    if(options.drivers>1 && !options.validate && screenshot.empty())grid.emplace(course,options.drivers,options.speed);
    const auto& run=grid?grid->pilots()[0]:solo;
    if(options.validate || !screenshot.empty()) {
        const auto lagoon=options.view==L"lagoon";
        if(options.validate || !lagoon) {
            for(unsigned tick=0;tick<Run::rate*140 && !run.finished();++tick) {
                const auto gate=run.next_gate();
                const auto craft=run.craft().position;
                const auto horizontal=[&](Vec p){return std::hypot(craft.x-p.x,craft.z-p.z);};
                const auto arrived=options.view==L"village"?gate==Course::village_gate && horizontal(Course::village)<160:
                    options.view==L"carrier"?gate+1==Course::carrier_gate && horizontal(Course::carrier+Vec{-250,0,0})<275:
                    options.view==L"entrance"?gate==Course::tunnel_in && horizontal(course.gates[Course::tunnel_in].center)<215:
                    options.view==L"tunnel"?gate==Course::tunnel_turn && course.tunnel_progress(craft)>.38f:
                    options.view==L"exit"?gate==Course::tunnel_out && course.tunnel_progress(craft)>.91f:
                    options.view==L"outlet"?gate>Course::tunnel_out:
                    options.view==L"waterfall"?gate==Course::lake_gate && horizontal(Course::lake)<145:
                    gate==Course::summit_gate && length(craft-course.gates[Course::summit_gate].center)<170;
                if(!options.validate && arrived)break;
                solo.step(reference_input(course,run,false,options.validate));
            }
        }
        if(options.validate) {
            if(!run.finished() || run.recoveries()!=0)throw std::runtime_error("Caldera Run did not complete its validation lap.");
            std::cout<<"{\"flight_ready\":true,\"rings\":"<<run.next_gate()<<",\"ticks\":"<<run.time_ticks()<<"}\n";
            return 0;
        }
        struct ComScope {HRESULT hr=CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED);~ComScope(){if(SUCCEEDED(hr))CoUninitialize();}} com;
        check(com.hr,"Flight capture COM initialization");
        controls.world=true;
        Renderer renderer(nullptr,nullptr,0,graphics);
        renderer.set_flight_mesh(flight_art::island(course));
        FlightHud hud;
        draw_flight(renderer,course,run,3.f,lagoon || options.view==L"outlet"?nullptr:&hud,
            false,false,0,nullptr,0,options.view==L"outlet");
        renderer.screenshot(screenshot);
        return 0;
    }

    SetProcessDPIAware();
    controls.world=true;
    GameHost host;
    host.open(borderless,graphics);
    auto& renderer=*host.presenter;
    renderer.set_flight_mesh(flight_art::island(course));
    BootWindowInput keys;
    const auto title=graphics.look==RaceLook::remastered?L"Stunt Race FX — Caldera Run · Remastered":
        graphics.look==RaceLook::n64?L"Stunt Race FX — Caldera Run · N64 Mode":L"Stunt Race FX — Caldera Run";
    GameScreen screen(host,title,boot_window_proc,&keys);
    std::unique_ptr<srf::Gamepad> controller_input;
    try { controller_input=std::make_unique<srf::Gamepad>(controller); }
    catch(const std::exception& e){std::clog<<"Flight controller: "<<e.what()<<'\n';}
    FlightHud hud;
    srf::FixedStepClock clock;
    using Clock=std::chrono::steady_clock;
    auto last=Clock::now();
    bool ready=true,paused=false,previous_enter=false,previous_r=false,previous_back=false,pending_recover=false;
    float picture_time=0,recovery_notice=0;
    const auto restart=[&] {
        if(grid)grid->restart();else solo.restart();
        clock.reset();keys.suppress_held();paused=false;pending_recover=false;
    };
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
        const bool focused=game_focused(host.window);
        const auto pad=controller_input?controller_input->poll_flight(focused,options.right_stick):srf::GamepadInput{};
        const bool escape=std::exchange(keys.escape,false);
        const bool start=(keys.key(VK_RETURN) && !previous_enter) || pad.pause;
        const bool retry=keys.key('R') && !previous_r;
        const bool recover=(keys.key(VK_BACK) && !previous_back) || pad.restart;
        previous_enter=keys.key(VK_RETURN);previous_r=keys.key('R');previous_back=keys.key(VK_BACK);
        const auto finished=grid?grid->finished():run.finished();
        if((!focused || pad.disconnected) && !ready && !finished){paused=true;pending_recover=false;}
        if(focused) {
            if(ready) {
                if(escape)return 0;
                if(start){ready=false;keys.suppress_held();}
            }else if(finished) {
                if(escape || recover)return 0;
                if(start || retry)restart();
            }else if(retry){
                restart();
            }else if(paused) {
                if(keys.key('Q') || recover)return 0;
                if(start || escape){paused=false;keys.suppress_held();}
            }else if(escape || pad.pause) {
                paused=true;pending_recover=false;
            }else if(recover && !run.countdown())pending_recover=true;
        }
        if(focused && !ready && !paused && !finished) {
            const auto t=std::chrono::duration<float>(elapsed).count();
            picture_time+=t;recovery_notice=std::max(0.f,recovery_notice-t);
            auto input=read_flight_input(keys,pad,options.invert_pitch);
            clock.accumulate(elapsed);
            clock.run([&](auto) {
                const auto before=run.recoveries();
                input.recover=std::exchange(pending_recover,false);
                if(grid) {
                    std::array<Input,Grid::capacity> inputs{input};
                    for(unsigned i=1;i<grid->pilots().size();++i)inputs[i]=bot_input(course,grid->pilots()[i],i);
                    grid->step(inputs);
                }else solo.step(input);
                if(run.recoveries()>before)recovery_notice=1.7f;
            });
        }
        draw_flight(renderer,course,run,picture_time,&hud,paused,ready,recovery_notice,grid?&*grid:nullptr);
    }
    return 0;
}
}
