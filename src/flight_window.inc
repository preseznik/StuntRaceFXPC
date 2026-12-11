namespace {
struct FlightOptions {
    bool right_stick{},invert_pitch{},validate{},coop{};
    unsigned drivers=1;
    unsigned kill_goal{};
    unsigned laps=3;
    unsigned coop_waves=srf::flight::Grid::coop_waves;
    srf::flight::DogfightDifficulty difficulty=srf::flight::DogfightDifficulty::easy;
    srf::EventSpeed speed{};
    std::wstring_view view=L"lagoon";
    std::filesystem::path coop_records;
};

void record_coop_wave(const FlightOptions& options,unsigned attempt,unsigned cleared) {
    if(options.coop_records.empty())return;
    std::ofstream record(options.coop_records,std::ios::app);
    record<<attempt<<'\t'<<cleared<<'\n';
}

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
    void lap_times(const srf::LapTimer& laps,COLORREF color) {
        if(!laps.completed())return;
        text(L"LAST "+timer(laps.last()),4,27,color);
        text(L"BEST "+timer(laps.best()),133,27,color);
    }
    void bar(int x,int y,int width,float amount,COLORREF color) {
        auto brush=static_cast<HBRUSH>(GetStockObject(DC_BRUSH));
        RECT track{x,y,x+width,y+6};
        SetDCBrushColor(dc,RGB(34,49,66));FillRect(dc,&track,brush);
        track.right=x+int(width*std::clamp(amount,0.f,1.f));
        SetDCBrushColor(dc,color);FillRect(dc,&track,brush);
    }
    void missed_marker(srf::flight::Vec offset,float yaw,unsigned tick,std::wstring_view label) {
        using namespace srf::flight;
        const auto direction=forward(yaw,0);
        const Vec right{direction.z,0,-direction.x};
        const auto angle=std::atan2(dot(offset,right),dot(offset,direction));
        const auto c=std::cos(angle),s=std::sin(angle);
        const auto color=(tick/(Run::rate/4))%2?RGB(255,230,102):RGB(255,91,67);
        text(label,0,29,color,true);
        constexpr std::array<POINT,7> shape{{{0,-12},{9,-2},{4,-2},{4,9},{-4,9},{-4,-2},{-9,-2}}};
        std::array<POINT,7> tip{};
        for(unsigned i=0;i<shape.size();++i)
            tip[i]={104+std::lround(c*shape[i].x-s*shape[i].y),50+std::lround(s*shape[i].x+c*shape[i].y)};
        const auto old_brush=SelectObject(dc,GetStockObject(DC_BRUSH));
        const auto old_pen=SelectObject(dc,GetStockObject(DC_PEN));
        SetDCBrushColor(dc,color);SetDCPenColor(dc,RGB(14,22,32));
        Polygon(dc,tip.data(),int(tip.size()));
        SelectObject(dc,old_brush);SelectObject(dc,old_pen);
    }
    void stunt_status(const srf::flight::Run& run,COLORREF color,int y=45) {
        using srf::flight::Maneuver;
        switch(run.maneuver()) {
        case Maneuver::barrel_roll: text(L"BARREL ROLL",0,y,color,true);break;
        case Maneuver::loop: text(L"HOLD UP FOR FULL LOOP",0,y,color,true);break;
        case Maneuver::half_loop_exit: text(L"HALF LOOP",0,y,color,true);break;
        case Maneuver::none: break;
        }
    }
    void radar(const srf::flight::Run& run,const srf::flight::Grid& grid,unsigned seat) {
        using namespace srf::flight;
        const int x=grid.coop()?181:177,y=grid.coop()?26:76;
        constexpr int r=21;
        const auto old_brush=SelectObject(dc,GetStockObject(DC_BRUSH));
        const auto old_pen=SelectObject(dc,GetStockObject(DC_PEN));
        SetDCBrushColor(dc,RGB(14,32,47)); SetDCPenColor(dc,RGB(89,138,152));
        Ellipse(dc,x-r,y-r,x+r+1,y+r+1);
        MoveToEx(dc,x,y-r+3,nullptr);LineTo(dc,x,y+r-2);
        MoveToEx(dc,x-r+3,y,nullptr);LineTo(dc,x+r-2,y);
        const auto& craft=run.craft();
        const auto nose=forward(craft.yaw,0);
        const Vec side{nose.z,0,-nose.x};
        const auto dot_at=[&](int px,int py,int size,COLORREF color) {
            RECT area{px-size,py-size,px+size+1,py+size+1};
            SetDCBrushColor(dc,color);
            FillRect(dc,&area,static_cast<HBRUSH>(GetStockObject(DC_BRUSH)));
        };
        const auto blip=[&](const Run& contact,COLORREF color) {
            if(&contact==&run || contact.down_ticks() || contact.health()<=0)return;
            const auto offset=contact.craft().position-craft.position;
            const auto spread=std::max(1850.f,std::hypot(offset.x,offset.z));
            const auto radius=float(r-3)/spread;
            dot_at(x+int(std::lround(dot(offset,side)*radius)),y-int(std::lround(dot(offset,nose)*radius)),1,color);
        };
        for(unsigned i=0;i<grid.pilots().size();++i)if(i!=seat)blip(grid.pilots()[i],grid.coop()?RGB(112,229,246):RGB(255,73,71));
        for(const auto& enemy:grid.enemies())blip(enemy,RGB(255,73,71));
        dot_at(x,y,1,RGB(230,250,255));
        dot_at(x,y-2,0,RGB(230,250,255));
        SelectObject(dc,old_brush);SelectObject(dc,old_pen);
    }
    void squad_icons(const srf::flight::Grid& grid,unsigned seat) {
        constexpr std::array<POINT,11> silhouette{{{0,-6},{2,-2},{6,2},{6,5},{2,3},{1,6},
            {-1,6},{-2,3},{-6,5},{-6,2},{-2,-2}}};
        const auto brush=static_cast<HBRUSH>(GetStockObject(DC_BRUSH));
        const auto old_brush=SelectObject(dc,brush);
        const auto old_pen=SelectObject(dc,GetStockObject(DC_PEN));
        for(unsigned i=0;i<grid.pilots().size();++i) {
            const int x=45+18*int(i),y=37;
            const bool alive=grid.pilots()[i].health()>0;
            const auto paint=flight_art::jet_markings[i];
            auto shape=silhouette;
            for(auto& point:shape) {point.x+=x;point.y+=y;}
            SetDCPenColor(dc,RGB(14,22,32));
            SetDCBrushColor(dc,alive?RGB(paint>>16,(paint>>8)&255,paint&255):RGB(83,100,116));
            Polygon(dc,shape.data(),int(shape.size()));
            if(alive) {
                const RECT cockpit{x-1,y-2,x+2,y+2};
                SetDCBrushColor(dc,RGB(236,245,242));
                FillRect(dc,&cockpit,brush);
            }else {
                SetDCPenColor(dc,RGB(255,87,83));
                MoveToEx(dc,x-4,y-3,nullptr);LineTo(dc,x+5,y+6);
                MoveToEx(dc,x+4,y-3,nullptr);LineTo(dc,x-5,y+6);
            }
            if(i==seat) {
                const RECT marker{x-2,y+7,x+3,y+8};
                SetDCBrushColor(dc,RGB(236,245,242));
                FillRect(dc,&marker,brush);
            }
        }
        SelectObject(dc,old_brush);SelectObject(dc,old_pen);
    }
    void draw(Renderer& renderer,const srf::flight::Course& course,const srf::flight::Run& run,const srf::flight::Run& view,
              bool paused,bool ready,float recovery_notice,const srf::flight::Grid* grid,unsigned seat) {
        using namespace srf::flight;
        std::fill_n(pixels,rgba.size(),0);
        constexpr auto gold=RGB(255,215,104),white=RGB(242,247,241),blue=RGB(127,239,243),pink=RGB(250,142,237);
        if(grid && grid->combat()) {
            const bool coop=grid->coop();
            const int alert_y=coop?54:35;
            if(coop) {
                const auto wave=grid->reinforcement_ticks()?grid->waves_cleared():grid->wave();
                const auto total=grid->wave_limit()?L" / "+std::to_wstring(grid->wave_limit()):std::wstring{};
                text((grid->wave_limit()?L"WAVE ":L"ENDLESS / WAVE ")+std::to_wstring(wave)+total,5,4,gold);
                text(L"ENEMIES "+std::to_wstring(grid->enemies_left()),5,17,white);
                text(L"SQUAD",5,31,blue);
                squad_icons(*grid,seat);
            }else {
                text(L"DOGFIGHT  /  FIRST TO "+std::to_wstring(grid->kill_goal()),0,3,gold,true);
                for(unsigned i=0;i<grid->pilots().size();++i)
                    text(L"P"+std::to_wstring(i+1)+L" "+std::to_wstring(grid->kills(i)),18+46*i,18,seat==i?gold:white);
            }
            text(L"HULL",5,102,white);
            text(L"SHIELD",105,102,blue);
            bar(5,116,91,run.health()/Run::max_health,RGB(106,234,143));
            bar(105,116,96,float(run.shield())/Run::max_shield,blue);
            radar(view,*grid,seat);
            if(grid->finished() || paused || ready || run.countdown() || run.down_ticks() || (coop && run.health()<=0)) {
                SelectObject(dc,large);
                const auto outcome=coop?(grid->winner()==0?L"SQUAD WINS":L"SQUAD LOST"):L"P"+std::to_wstring(grid->winner()+1)+L" WINS";
                text(grid->finished()?outcome:paused?L"PAUSED":ready?(coop?L"DOGFIGHT CO-OP":L"DOGFIGHT"):
                    coop && run.health()<=0?L"DOWNED":run.ground_impact()?L"CRASH":run.down_ticks()?L"RESPAWNING":
                    std::to_wstring((run.countdown()+Run::rate-1)/Run::rate),0,49,gold,true);
                SelectObject(dc,font);
                if(ready)text(L"ENTER / START  FLY",0,72,blue,true);
                else if(paused)text(L"ESC / START  RESUME",0,72,blue,true);
                else if(grid->finished())text(L"R / START  RETRY     ESC / VIEW  EXIT",0,72,blue,true);
                else if(coop && run.health()<=0)text(L"REJOIN IN THE NEXT WAVE",0,72,blue,true);
            }else if(coop && grid->reinforcement_ticks()) {
                text(L"WAVE CLEARED  /  NEXT IN "+std::to_wstring((grid->reinforcement_ticks()+Run::rate-1)/Run::rate),0,alert_y,blue,true);
            }else if(std::hypot(run.craft().position.x-Course::arena.x,run.craft().position.z-Course::arena.z)>Course::arena_radius) {
                text(L"RETURN TO ARENA",0,coop?alert_y:31,gold,true);
            }else if(run.surge_ticks()) {
                text(L"SURGE BOOST",0,coop?alert_y:36,gold,true);
            }else if(run.maneuver()!=Maneuver::none) {
                stunt_status(run,gold,coop?alert_y:45);
            }else {
                const auto& craft=run.craft();
                const auto nose=forward(craft.yaw,0);
                const auto side=unit(cross(Vec{0,1,0},nose));
                Vec rival{};
                auto nearest=std::numeric_limits<float>::max();
                const auto& contacts=coop?grid->enemies():grid->pilots();
                for(const auto& contact:contacts) {
                    if(&contact==&run || contact.down_ticks() || contact.health()<=0)continue;
                    const auto difference=contact.craft().position-craft.position;
                    const auto distance=length(difference);
                    if(distance<nearest) {nearest=distance;rival=difference;}
                }
                if(nearest>350 && nearest<std::numeric_limits<float>::max()) {
                    const auto metres=std::to_wstring(int(nearest/50)*50)+L" M";
                    const auto across=dot(side,rival);
                    const auto ahead=dot(nose,rival);
                    text(ahead>0 && std::abs(across)<ahead*.30f?L"RIVAL AHEAD  "+metres:
                        across<0?L"<  RIVAL  "+metres:L"RIVAL  "+metres+L"  >",0,alert_y,blue,true);
                }
            }
            present(renderer);
            return;
        }
        if(run.countdown() && !ready && !paused) {
            text(L"APPROACHING GRID  "+std::to_wstring((run.countdown()+Run::rate-1)/Run::rate),0,97,gold,true);
            present(renderer);
            return;
        }
        const auto& craft=run.craft();
        const unsigned gate=std::min(Course::gate_count,run.next_gate()+1);
        text(L"RING "+std::to_wstring(gate)+L" / "+std::to_wstring(Course::gate_count),4,3,gold);
        text(timer(run.time_trial()?run.laps().elapsed(run.time_ticks()):run.time_ticks()),162,3,white);
        if(run.time_trial()) {
            text(L"LAP "+std::to_wstring(run.laps().completed()+1),4,15,blue);
            lap_times(run.laps(),white);
        }else if(grid)text(L"LAP "+std::to_wstring(run.lap())+L" / "+std::to_wstring(run.race_laps()),4,27,blue);
        const auto next=run.next_gate();
        const auto leg=next<=Course::village_gate?L"FISHING VILLAGE":
            next<=Course::carrier_gate+2?L"CARRIER PASS":next<=Course::tunnel_out?L"LAVA TUBE":
            next<=Course::lake_gate?L"WATERFALL LAKE":next<=Course::summit_gate?L"VOLCANO SUMMIT":
            next<Course::finish_gate?L"COAST RETURN":run.time_trial()?L"LAP LINE":L"FINISH LINE";
        text(leg,0,3,blue,true);
        text(std::to_wstring(std::lround(craft.speed*3.6f))+L" KM/H",4,114,white);
        text(std::to_wstring(int(craft.position.y))+L" M",79,114,blue);
        text(L"BOOST "+std::to_wstring(int(craft.boost_charge*100))+L"%",149,114,run.refill_notice()?pink:blue);
        const auto finished=grid?grid->finished():run.finished();
        if(grid && !ready && !run.countdown())
            text(L"POS "+std::to_wstring(grid->position(seat))+L" / "+std::to_wstring(grid->pilots().size()),4,17,blue);
        if(paused || finished || run.finished() || ready) {
            SelectObject(dc,large);
            if(finished)text(L"RUN COMPLETE",0,46,gold,true);
            else if(run.finished())text(L"FINISHED",0,46,gold,true);
            else if(paused)text(L"PAUSED",0,44,gold,true);
            else if(ready)text(L"CALDERA RUN",0,45,gold,true);
            SelectObject(dc,font);
            if(finished) {
                text(run.finished()?L"FINAL TIME  "+timer(run.time_ticks()):L"RESULTS CLOSED",0,68,white,true);
                text(L"R / START  RETRY     ESC / VIEW  EXIT",0,82,blue,true);
            }else if(run.finished()) {
                text(L"FINAL TIME  "+timer(run.time_ticks()),0,68,white,true);
                text(L"WAITING FOR OTHER PILOTS",0,82,blue,true);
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
            if(run.down_ticks())text(run.ground_impact()?L"CRASH  /  RESETTING":L"SPLASHDOWN  /  RESETTING",0,31,gold,true);
            else if(run.missed_checkpoint())missed_marker(course.gates[run.next_gate()].center-craft.position,run.camera_yaw(),
                run.scene_ticks(),L"MISSED RING");
            else if(run.maneuver()!=Maneuver::none)stunt_status(run,gold);
            else if(run.time_ticks()<Run::rate)text(L"GO",0,31,gold,true);
            else if(recovery_notice>0)text(L"CHECKPOINT RESET   +3 SEC",0,17,gold,true);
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

int event_side_input(const BootWindowInput& keys,const srf::GamepadInput& pad) {
    const bool left=keys.key('Z'),right=keys.key('X');
    return left || right?int(right)-int(left):pad.side_action;
}

srf::flight::Input read_flight_input(const BootWindowInput& keys,const srf::GamepadInput& pad,bool invert) {
    const auto turn=float(keys.key('D'))-float(keys.key('A'));
    const auto climb=float(keys.key('W'))-float(keys.key('S'));
    const bool maneuver=keys.key(VK_SHIFT) || pad.flight_maneuver;
    return {turn!=0?turn:pad.look_x,climb!=0?climb:pad.look_y*(maneuver || invert?-1.f:1.f),
            keys.key(VK_UP) || (pad.requested&0x10),keys.key(VK_DOWN) || (pad.requested&0x40),
            keys.key(VK_SPACE) || (pad.requested&0x400),false,keys.key('F') || pad.flight_fire,maneuver,0,event_side_input(keys,pad)};
}

void draw_flight(Renderer& renderer,const srf::flight::Course& course,const srf::flight::Run& run,
                 float time,FlightHud* hud=nullptr,bool paused=false,bool ready=false,float recovery_notice=0,
                 const srf::flight::Grid* grid=nullptr,unsigned seat=0,bool inspect_outlet=false,float finish_time=0) {
    using namespace srf::flight;
    using namespace flight_art;
    const Run* camera=&run;
    if(grid && grid->coop() && !grid->finished() && run.health()<=0) {
        const auto pilot=std::ranges::find_if(grid->pilots(),[](const Run& p){return p.health()>0 && !p.down_ticks();});
        if(pilot!=grid->pilots().end())camera=&*pilot;
    }
    const auto& craft=camera->craft();
    Mesh objects;
    Mesh aircraft;
    objects.reserve(4600);
    const bool dogfight=grid && grid->combat();
    const auto flash=.5f+.5f*std::sin(time*6);
    const auto visible_gates=dogfight?0u:std::min(Course::finish_gate,run.next_gate()+5);
    for(unsigned i=run.next_gate();i<visible_gates;++i) {
        const auto& gate=course.gates[i];
        const auto active=i==run.next_gate();
        ring(objects,gate.center,gate.direction,gate.radius,active?9.f:6.f,
             active?tint(rgb(0xffbe55),.83f+.17f*flash):rgb(0x55c5cc),active?rgb(0xffeb9c):rgb(0x307583));
    }
    const auto line_distance=length(course.start_finish().center-craft.position);
    if(!dogfight && line_distance<1100.f)
        air_start_finish(objects,course.start_finish(),time,run.countdown() || run.next_gate()>=Course::finish_gate);
    if(dogfight) {
        for(unsigned i=0;i<Course::shields.size();++i)if(grid->shield_active(i))
            boost_pickup(objects,Course::shields[i],time,true);
        for(const auto& gate:Course::dogfight_rings)surge_ring(objects,gate,time);
    }else for(std::size_t i=0;i<course.boost_pickups.size();++i)
        if(run.pickup_active(i) && length(run.pickup_position(i)-craft.position)<900.f) {
            boost_pickup(objects,run.pickup_position(i),time);
            if(run.pickup_pulling(i))pickup_trail(objects,run.pickup_position(i),craft.position,time);
        }
    const auto draw_pilot=[&](const Run& pilot,unsigned livery) {
        jet_water_effects(objects,pilot);
        ground_crash(objects,pilot);
        if(dogfight && pilot.down_ticks() && pilot.health()<=0)knockout_burst(objects,pilot);
        if(!pilot.finished())for(const auto& pulse:pilot.pulses())if(pulse.ticks_left)laser_pulse(objects,pulse);
        for(const auto& impact:pilot.impacts())if(impact.ticks_left)energy_splash(objects,impact);
        if(pilot.visible() && (!grid || !grid->coop() || pilot.health()>0))jet(aircraft,pilot.craft(),livery);
        const auto gap=length(pilot.craft().position-craft.position);
        if(dogfight && livery!=seat && pilot.visible() && !pilot.down_ticks() && gap>45.f && gap<530.f) {
            const auto above=pilot.craft().position+Vec{0,21,0};
            const auto side=unit(cross(Vec{0,1,0},forward(craft.yaw,0)));
            const auto plate=[&](float y,float amount,unsigned color) {
                const auto left=above-side*18.f+Vec{0,y,0},right=left+side*(36.f*amount);
                quad(objects,left,right,right+Vec{0,2.1f,0},left+Vec{0,2.1f,0},rgb(color),Material::flat,
                    SurfaceFinish::illuminated_sign);
            };
            plate(0,1.f,0x293d53);
            plate(.08f,pilot.health()/Run::max_health,grid->coop() && livery<4?0x82eaf3:0xff796e);
            plate(3,float(pilot.shield())/Run::max_shield,0x84e7ff);
        }
    };
    if(grid) {
        for(unsigned i=0;i<grid->pilots().size();++i)
            if(i==seat || !grid->pilots()[i].finished())draw_pilot(i==seat?run:grid->pilots()[i],i);
        for(const auto& enemy:grid->enemies())if(enemy.health()>0 || enemy.down_ticks())draw_pilot(enemy,4);
    }else draw_pilot(run,0);
    eruption(objects,course,time);
    animate_waterfall(objects,time);
    const auto aim=forward(craft.yaw,craft.pitch);
    const auto t=std::min(run.approach_progress()/.68f,1.f);
    const auto orbit=1.f-t*t*(3-2*t);
    const auto angle=camera->camera_yaw()+std::numbers::pi_v<float>*orbit+finish_time*.42f;
    const auto surface=camera->down_ticks()?std::optional<float>{}:course.water_level(craft.position);
    const auto skim=surface?std::clamp((48.f-(craft.position.y-*surface))/34.f,0.f,1.f):0.f;
    const auto with_target=camera->ground_impact()?camera->ground_impact()->position+Vec{0,10,0}:
        camera->down_ticks() && camera->water_impact()?camera->water_impact()->position+Vec{0,7,0}:
        craft.position+aim*((finish_time>0?0.f:camera->maneuver()==Maneuver::none?17.f:7.f)*(1-orbit))+Vec{0,4-11*skim,0};
    controls.yaw=-angle;
    const auto frame_gate=run.countdown() || run.next_gate()>=Course::finish_gate;
    const auto lift=frame_gate? .21f*(1-orbit)*std::clamp((line_distance-12.f)/88.f,0.f,1.f):0.f;
    controls.pitch=camera->ground_impact()?-.37f:camera->down_ticks() && camera->water_impact()?-.24f:
        finish_time>0?-.24f:camera->maneuver()==Maneuver::loop?std::sin(craft.pitch)*.42f-.15f:craft.pitch*.72f-.15f+lift;
    controls.target_x=with_target.x*scale;controls.target_y=with_target.y*scale;controls.target_z=with_target.z*scale;
    const auto camera_forward=forward(angle,controls.pitch);
    const auto boost_view=std::clamp((craft.speed/run.power()-122.f)/136.f,0.f,1.f);
    const auto chase_distance=58+5*boost_view-9*orbit+12*skim;
    const auto distance=course.blocked(with_target-camera_forward*chase_distance,1)?31.f:chase_distance;
    controls.distance=distance*scale;controls.zoom=1.48f-.17f*boost_view-.12f*skim;
    if(inspect_outlet) {
        const auto target=Course::outlet+Vec{0,26,0};
        const auto sight=target-Vec{744,274,787};
        controls.yaw=-std::atan2(sight.x,sight.z);
        controls.pitch=std::atan2(sight.y,std::hypot(sight.x,sight.z));
        controls.target_x=target.x*scale;controls.target_y=target.y*scale;controls.target_z=target.z*scale;
        controls.distance=length(sight)*scale;controls.zoom=1.26f;
    }
    renderer.set_race_phase(time*14.f);
    objects.insert(objects.end(),aircraft.begin(),aircraft.end());
    renderer.update_flight_mesh(objects,aircraft);
    if(hud)hud->draw(renderer,course,finish_time>0 && grid?grid->pilots()[seat]:run,*camera,paused,ready,recovery_notice,grid,seat);
    renderer.render();
}

#include "flight_lan.inc"

int play_flight(const FlightOptions& options,const std::filesystem::path& controller,
                const std::filesystem::path& screenshot,bool borderless,const RaceGraphics& graphics,int lan_seat,bool drop_in) {
    using namespace srf::flight;
    const Course course;
    if(options.validate && options.drivers>1) {
        Grid checks(course,options.drivers,options.speed,options.kill_goal,options.laps,options.difficulty,options.coop,options.coop_waves);
        const auto wave_check=options.coop_waves?options.coop_waves:Grid::coop_waves;
        for(unsigned tick=0;tick<Run::rate*std::max(480u,140*options.laps+40) && !checks.finished();++tick) {
            std::array<Input,Grid::capacity> inputs{};
            for(unsigned i=0;i<options.drivers;++i)inputs[i]=checks.controls_for(i);
            const auto before=checks.waves_cleared();
            checks.step(inputs);
            if(checks.waves_cleared()!=before) {
                record_coop_wave(options,1,checks.waves_cleared());
                if(checks.waves_cleared()==wave_check)break;
            }
        }
        if(options.coop) {
            if(checks.waves_cleared()!=wave_check)throw std::runtime_error("Co-op bots did not clear the enemy waves.");
            std::cout<<"{\"dogfight_coop_ready\":true,\"waves\":"<<checks.waves_cleared()<<",\"pilots\":"<<options.drivers<<"}\n";
            return 0;
        }
        if(options.kill_goal) {
            if(!checks.finished())throw std::runtime_error("Dogfight bots did not reach the kill limit.");
            std::cout<<"{\"dogfight_ready\":true,\"kills\":"<<checks.kills(checks.winner())<<",\"pilots\":"<<options.drivers<<"}\n";
            return 0;
        }
        if(!std::ranges::all_of(checks.pilots(),&Run::finished))throw std::runtime_error("A flight bot missed the finish.");
        std::cout<<"{\"flight_grid\":"<<options.drivers<<",\"rings\":"<<Course::gate_count<<",\"laps\":"<<options.laps<<"}\n";
        return 0;
    }
    if(lan_seat>=0)return play_flight_lan(options,course,controller,screenshot,borderless,graphics,unsigned(lan_seat),drop_in);
    Run solo(course,0,1,options.speed,options.drivers==1?RunMode::time_trial:RunMode::race);
    std::optional<Grid> grid;
    const bool inspect_finish=options.view==L"finish-camera" && !screenshot.empty();
    if(options.drivers>1 && !options.validate && (screenshot.empty() || options.view==L"approach" || inspect_finish || options.kill_goal || options.coop))
        grid.emplace(course,options.drivers,options.speed,options.kill_goal,options.laps,options.difficulty,options.coop,options.coop_waves);
    const auto& run=grid?grid->pilots()[0]:solo;
    if(options.validate || !screenshot.empty()) {
        const auto lagoon=options.view==L"lagoon";
        std::optional<Run> coast;
        if(inspect_finish && grid && !grid->combat()) {
            for(unsigned tick=0;tick<Run::rate*(140*options.laps+40) && !run.finished() && !grid->finished();++tick) {
                std::array<Input,Grid::capacity> inputs{};
                for(unsigned i=0;i<grid->pilots().size();++i)inputs[i]=grid->controls_for(i);
                grid->step(inputs);
            }
            if(!run.finished())throw std::runtime_error("The capture pilot did not finish.");
            coast.emplace(run);
            coast->resume_for_finish_camera();
            for(unsigned tick=0;tick<Run::rate*2;++tick)coast->step(reference_input(course,*coast));
            if(length(coast->craft().position-run.craft().position)<75.f)throw std::runtime_error("The finish pilot did not coast.");
        }else if(grid && grid->combat()) {
            const auto inspect_ring=options.view==L"surge-ring";
            const auto& ring=Course::dogfight_rings.front();
            for(unsigned tick=0;tick<Run::rate*(inspect_ring?25:options.coop?6:9) && !grid->finished();++tick) {
                std::array<Input,Grid::capacity> inputs{};
                for(unsigned i=0;i<grid->pilots().size();++i)inputs[i]=grid->controls_for(i);
                if(inspect_ring) {
                    const auto& craft=run.craft();
                    const auto offset=ring.center-craft.position;
                    if(length(offset)<210.f)break;
                    const auto desired_yaw=std::atan2(offset.x,offset.z);
                    const auto desired_pitch=std::atan2(offset.y,std::hypot(offset.x,offset.z));
                    inputs[0]={std::clamp(std::remainder(desired_yaw-craft.yaw,2*std::numbers::pi_v<float>)*3,-1.f,1.f),
                        std::clamp((2*desired_pitch-craft.pitch)/.66f,-1.f,1.f),true};
                }
                grid->step(inputs);
            }
            if(inspect_ring && length(ring.center-run.craft().position)>=210.f)
                throw std::runtime_error("The capture pilot did not reach the surge ring.");
        }else if(!options.validate && (options.view==L"ground-crash" || options.view==L"barrel-roll" || options.view==L"missed-ring")) {
            for(unsigned tick=0;tick<Run::countdown_ticks;++tick)solo.step({});
            if(options.view==L"barrel-roll") {
                for(unsigned tick=0;tick<Run::rate;++tick)solo.step({0,1});
                for(unsigned tick=0;tick<Run::rate/2;++tick)solo.step({});
                Input roll{};roll.side_action=1;solo.step(roll);
                for(unsigned tick=0;tick<Run::rate*3/10;++tick)solo.step({});
                if(run.maneuver()!=Maneuver::barrel_roll)throw std::runtime_error("The capture pilot did not roll.");
            }else if(options.view==L"missed-ring") {
                for(unsigned tick=0;tick<Run::rate*9 && !run.missed_checkpoint();++tick)
                    solo.step({0,tick<Run::rate*4?1.f:0.f});
                if(!run.missed_checkpoint())throw std::runtime_error("The capture pilot did not miss the ring.");
            }else {
                for(unsigned tick=0;tick<Run::rate;++tick)solo.step({0,1});
                const Vec shore{-910,course.altitude(-910,-445)-20,-445};
                for(unsigned tick=0;tick<Run::rate*10 && !run.ground_impact();++tick) {
                    const auto& craft=run.craft();
                    const auto offset=shore-craft.position;
                    const auto yaw=std::remainder(std::atan2(offset.x,offset.z)-craft.yaw,2*std::numbers::pi_v<float>);
                    const auto pitch=std::atan2(offset.y,std::hypot(offset.x,offset.z));
                    solo.step({std::clamp(yaw*2.7f,-1.f,1.f),std::clamp((pitch*2-craft.pitch)/.66f,-1.f,1.f)});
                }
                if(!run.ground_impact())throw std::runtime_error("The capture pilot did not hit the ground.");
                for(unsigned tick=0;tick<Run::rate/5;++tick)solo.step({});
            }
        }else if(!options.validate && (options.view==L"wake" || options.view==L"splashdown")) {
            const auto crash=options.view==L"splashdown";
            for(unsigned tick=0;tick<Run::countdown_ticks;++tick)solo.step({});
            for(unsigned tick=0;tick<Run::rate;++tick)solo.step({1.f});
            for(unsigned tick=0;tick<Run::rate*5;++tick) {
                solo.step({0,-.52f});
                if(crash && run.water_impact()) {
                    for(unsigned frame=0;frame<Run::rate/5;++frame)solo.step({});
                    break;
                }
                if(!crash && run.craft().position.y<16.f)break;
            }
        }else if(!options.validate && options.view==L"boost-pickup") {
            const auto leg=course.boost_pickups.front().after_gate+1;
            for(unsigned tick=0;tick<Run::rate*35 && run.pickup_active(0);++tick) {
                auto input=reference_input(course,run);
                input.boost=run.next_gate()==leg;
                solo.step(input);
                if(run.pickup_pulling(0) && length(run.pickup_position(0)-run.craft().position)<58.f)break;
            }
        }else if(!options.validate && (lagoon || options.view==L"approach" || options.view==L"start-line")) {
            const auto ticks=lagoon?Run::countdown_ticks:options.view==L"start-line"?Run::countdown_ticks*3/5:Run::rate/2;
            for(unsigned tick=0;tick<ticks;++tick) {
                if(grid)grid->step(std::array<Input,Grid::capacity>{});
                else solo.step({});
            }
        }else {
            const auto max_laps=options.validate?2u:1u;
            for(unsigned tick=0;tick<Run::rate*140*max_laps && !run.finished() &&
                run.laps().completed()<max_laps;++tick) {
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
                    options.view==L"finish-line"?gate==Course::finish_gate && length(craft-course.start_finish().center)<290:
                    gate==Course::summit_gate && length(craft-course.gates[Course::summit_gate].center)<170;
                if(!options.validate && arrived)break;
                solo.step(reference_input(course,run,false,options.validate));
            }
        }
        if(options.validate) {
            if(run.laps().completed()!=2 || run.recoveries()!=0)
                throw std::runtime_error("Caldera Run did not complete its validation laps.");
            std::cout<<"{\"flight_ready\":true,\"rings\":"<<Course::gate_count
                     <<",\"ticks\":"<<run.time_ticks()<<",\"laps\":"<<run.laps().completed()
                     <<",\"best_ticks\":"<<run.laps().best()<<"}\n";
            return 0;
        }
        struct ComScope {HRESULT hr=CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED);~ComScope(){if(SUCCEEDED(hr))CoUninitialize();}} com;
        check(com.hr,"Flight capture COM initialization");
        controls.world=true;
        Renderer renderer(nullptr,nullptr,0,graphics);
        renderer.set_flight_mesh(flight_art::island(course),race_banner_art::Theme::caldera);
        FlightHud hud;
        draw_flight(renderer,course,coast?*coast:run,3.f,(!grid || !grid->combat()) && (lagoon || options.view==L"outlet")?nullptr:&hud,
            false,false,0,grid?&*grid:nullptr,0,options.view==L"outlet",coast?2.f:0.f);
        renderer.screenshot(screenshot);
        return 0;
    }

    SetProcessDPIAware();
    controls.world=true;
    GameHost host;
    host.open(borderless,graphics);
    PauseMenu pause_menu(host,PauseMenu::Layout::style_row);
    const auto bind=[&]{host.presenter->set_flight_mesh(flight_art::island(course),race_banner_art::Theme::caldera);};
    bind();
    BootWindowInput keys;
    const auto title=[&]{return options.coop?L"Stunt Race FX — Dogfight Co-op":options.kill_goal?L"Stunt Race FX — Caldera Dogfight":
        host.look==RaceLook::remastered?L"Stunt Race FX — Caldera Run · Remastered":
        host.look==RaceLook::n64?L"Stunt Race FX — Caldera Run · N64 Mode":L"Stunt Race FX — Caldera Run";};
    GameScreen screen(host,title(),boot_window_proc,&keys);
    std::unique_ptr<srf::Gamepad> controller_input;
    try { controller_input=std::make_unique<srf::Gamepad>(controller); }
    catch(const std::exception& e){std::clog<<"Flight controller: "<<e.what()<<'\n';}
    FlightHud hud;
    srf::FixedStepClock clock;
    using Clock=std::chrono::steady_clock;
    auto last=Clock::now();
    bool ready=true,paused=false,previous_enter=false,previous_r=false,previous_back=false,pending_recover=false;
    float picture_time=0,recovery_notice=0;
    std::optional<Run> coaster;
    srf::FixedStepClock finish_clock;
    float finish_time=0;
    unsigned attempt=1;
    const auto restart=[&] {
        if(grid)grid->restart();else solo.restart();
        ++attempt;
        coaster.reset();finish_clock.reset();finish_time=0;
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
                    const auto previous_wave=grid->waves_cleared();
                    std::array<Input,Grid::capacity> inputs{input};
                    for(unsigned i=1;i<grid->pilots().size();++i)inputs[i]=grid->controls_for(i);
                    grid->step(inputs);
                    if(grid->waves_cleared()!=previous_wave)record_coop_wave(options,attempt,grid->waves_cleared());
                }else solo.step(input);
                if(run.recoveries()>before)recovery_notice=1.7f;
            });
        }
        if(grid && !grid->combat() && (grid->finished() || run.finished())) {
            if(!coaster) {
                coaster.emplace(run);
                coaster->resume_for_finish_camera();
            }
            if(focused) {
                finish_time+=std::chrono::duration<float>(elapsed).count();
                if(finished)picture_time+=std::chrono::duration<float>(elapsed).count();
                finish_clock.accumulate(elapsed);
                finish_clock.run([&](auto){
                    coaster->step(reference_input(course,*coaster));
                    if(coaster->finished())coaster->resume_for_finish_camera();
                });
            }
        }
        if(pause_menu.update(paused,focused,controller_input.get())){
            bind();SetWindowTextW(host.window,title());
        }
        draw_flight(*host.presenter,course,coaster?*coaster:run,picture_time,&hud,paused,ready,recovery_notice,grid?&*grid:nullptr,0,false,finish_time);
    }
    return 0;
}
}
