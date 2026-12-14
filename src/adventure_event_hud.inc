void flight_hud(Renderer& renderer,const adv::Session& session,unsigned index,bool can_start){
    bitmap.clear();
    const auto& job=session.dispatch;
    if(job)index=unsigned(job->job);
    const unsigned tier=job?job->tier:std::min(2u,session.profile.jobs[index]);
    constexpr auto ink=RGB(15,33,43);
    if(index==unsigned(adv::Job::invasion)){
        if(bitmap.scale>1)bitmap.panel(45,7,166,30,4,ink);
        else bar(45,7,166,30,ink);
        std::wstring title=L"Alien invasion   /   "+std::to_wstring(tier+1);
        if(job)title+=L"    "+std::to_wstring(job->invasion->cleared)+L"/"+std::to_wstring(3+tier);
        small(title,46,9,210,gold,DT_CENTER);
        small(job?L"Shift / RB   Pulse":can_start?L"Enter / D-down   Start":L"Host starts the event",46,22,210,mint,DT_CENTER);
        bitmap.overlay(renderer.pause_panel);
        return;
    }
    if(bitmap.scale>1)bitmap.panel(30,7,196,42,5,ink);
    else bar(30,7,196,42,ink);
    auto title=island_text(adv::job_names[index])+L"   /   "+std::to_wstring(tier+1);
    if(!can_start && !job)title=L"LAN  /  Awaiting dispatch";
    if(job && party->online() && (job->loaded || job->hold))title+=L"   P"+std::to_wstring(job->pilot+1);
    small(title,33,9,223,gold,DT_CENTER);
    std::wstring prompt=can_start?L"Tab / D-up  Next     Enter / D-down  Start":L"Host selects the rescue";
    if(job){
        prompt=job->loaded && job->pilot!=party->seat()?L"Escort P"+std::to_wstring(job->pilot+1):
            job->hold?job->loaded?L"Delivering":L"Loading":L"Hover in ring below 22 m";
        const int width=int(job->hold*188/job->duration());
        bar(34,46,188,2,RGB(44,76,87));
        if(width)bar(34,46,width,2,mint);
    }
    small(prompt,32,21,224,cream,DT_CENTER);
    small(L"Space / X  Climb     Shift / RB  Descend",32,33,224,mint,DT_CENTER);
    bitmap.overlay(renderer.pause_panel);
}
// The briefing, grid lights and free-drive prompt share the pause overlay.
void event_hud(Renderer& renderer,const adv::Session& session,std::optional<unsigned> ready,
               double briefing,unsigned tick,unsigned go_ticks,bool drafting=false){
    auto& layer=renderer.pause_panel;
    const unsigned remaining=session.countdown();
    if(!session.race && !session.sprint && !session.pursuit && !ready && !remaining && !go_ticks && !drafting){layer.clear();return;}
    constexpr auto ink=RGB(15,33,43),dark=RGB(27,54,62),red=RGB(255,88,73);
    constexpr UINT center=DT_CENTER|DT_SINGLELINE;
    quality(renderer.modern_ui());
    bitmap.clear();
    if(drafting && !remaining && !go_ticks){
        // Short airflow streaks at the edges, clear of the road and GPS.
        for(int side:{-1,1})for(int i=0;i<3;++i){
            const int phase=(tick+5*i)%12;
            const int x=128+side*(87+3*phase),y=76+10*i+phase;
            line(x,y,x+side*9,y+3+i,i==1?mint:cream);
        }
        if(!session.race && !session.sprint && !session.pursuit && !ready){bitmap.overlay(layer);return;}
    }
    if(session.race || session.sprint || session.pursuit){
        const auto& race=session.race;
        const auto counter=[&](int x,const wchar_t* label,unsigned value,unsigned total,COLORREF color){
            if(bitmap.scale>1){
                bitmap.panel(x,9,66,20,5,ink);
                bitmap.panel(x+4,14,2,10,1,color);
                small(label,x+9,14,x+32,color);
                bitmap.heading(std::to_wstring(value)+L"/"+std::to_wstring(total),{x+29,9,x+63,29},RGB(245,250,255),12,DT_CENTER);
                return;
            }
            bar(x,9,66,20,ink);bar(x,9,3,20,color);
            small(label,x+7,14,x+32,color);
            bitmap.text(std::to_wstring(value)+L"/"+std::to_wstring(total),{x+29,12,x+63,28},center,cream);
        };
        const auto& duel=session.pursuit;
        if(duel){
            const auto& course=adv::challenge(*session.active);
            const auto meter=[&](int y,const wchar_t* name,double progress,COLORREF color){
                small(name,51,y,89,color);
                bar(90,y+3,111,5,dark);
                const int width=int(111*std::clamp(progress,0.,1.));
                if(width)bar(90,y+3,width,5,color);
                bar(90+width,y+2,2,7,cream);
            };
            if(!remaining && !go_ticks && !session.pursuit_finished()){
                if(bitmap.scale>1)bitmap.panel(45,7,166,30,4,ink);
                else bar(45,7,166,30,ink);
                meter(10,L"YOU",course.progress(duel->previous),mint);
                const bool boat=course.event==adv::ferry_dash;
                meter(22,boat?L"FERRY":course.event==adv::jet_dash?L"JET":L"TRAIN",
                      boat?double(session.pursuit_ticks())/course.duration:course.progress(course.rival(session.pursuit_ticks())),gold);
            }
        }else{
            counter(8,L"POS",race?race->place:session.sprint->place,4,gold);
            if(race)counter(182,L"LAP",race->lap(session.island.circuits[race->id]),2,mint);
            else counter(182,L"GATE",session.gate+1,unsigned(session.island.gates[*session.active].size()),mint);
        }
        if(duel?session.pursuit_finished():race?race->finished:session.sprint->finished){
            const auto animation=duel?duel->finish_ticks:race?race->finish_ticks:session.sprint->finish_ticks;
            const auto title=duel?(duel->won?L"YOU WIN!":L"TOO LATE"):L"FINISH!";
            const double t=double(animation)/adv::CircuitRace::celebration;
            const double edge=std::clamp(std::min(t,1.-t)*7.,0.,1.);
            const int x=32+int((t<.5?-226.:226.)*(1.-edge)*(1.-edge));
            const int y=duel?7:49;
            if(bitmap.scale>1)bitmap.panel(x,y,192,55,6,ink);
            else {bar(x,y,192,55,ink);bar(x,y,192,2,gold);bar(x,y+53,192,2,mint);}
            for(int side:{0,1})for(int j=0;j<3;++j)for(int i=0;i<6;++i)
                if((i+j+animation/3)%2)bar(x+8+146*side+5*i,y+8+5*j,5,5,cream);
            if(bitmap.scale>1)bitmap.heading(title,{x+39,y+2,x+153,y+26},gold,16,DT_CENTER);
            else bitmap.text(title,{x+39,y+7,x+153,y+25},center,gold);
            small(duel?showdown_time(session.elapsed):island_time(race?race->ticks:session.elapsed),x,y+25,x+192,mint,DT_CENTER);
            small(island_text(session.notice),x,y+38,x+192,cream,DT_CENTER);
        }
        if(!remaining && !go_ticks){bitmap.overlay(layer);return;}
    }
    if(remaining || go_ticks){
        const int seconds=int((remaining+adv::hz-1)/adv::hz);
        const auto color=seconds?red:mint;
        if(bitmap.scale>1)bitmap.panel(95,10,66,38,7,ink);
        else {bar(95,12,66,34,ink);bar(99,10,58,38,ink);}
        for(int i=0;i<3;++i){
            const int x=105+18*i;
            const auto lamp=i<4-seconds?color:dark;
            if(bitmap.scale>1)bitmap.panel(x,14,10,10,5,lamp);
            else {bar(x,16,10,6,lamp);bar(x+2,14,6,10,lamp);}
        }
        if(bitmap.scale>1)bitmap.heading(seconds?std::to_wstring(seconds):L"GO!",{95,24,161,46},seconds?cream:mint,15,DT_CENTER);
        else if(seconds){
            // Seven-segment numerals sized for a chase camera and low resolutions.
            constexpr int masks[]{0,0x06,0x5b,0x4f};
            constexpr int segments[][4]{{0,0,10,2},{8,0,2,8},{8,7,2,8},{0,13,10,2},
                                        {0,7,2,8},{0,0,2,8},{0,6,10,2}};
            for(int k=0;k<7;++k)if(masks[seconds]&(1<<k)){
                auto [x,y,w,h]=segments[k];bar(123+x,28+y,w,h,cream);
            }
        }else bitmap.text(L"GO!",{95,28,161,45},center,mint);
    }else if(briefing>0){
        const auto id=*ready;
        const auto& island=session.island;
        const bool sprint=id>=adv::sound_start && id<=adv::cinder_start;
        const bool duel=id==adv::ferry || id==adv::train_start || id==adv::jet_start;
        const bool arena=id>=arena_destination,circuit=!arena && id>=adv::site_count;
        if(bitmap.scale>1){bitmap.panel(19,60,218,101,7,ink);bitmap.panel(26,71,79,80,5,dark);}
        else {bar(19,63,218,98,ink);bar(23,60,210,3,gold);bar(26,71,79,80,dark);}
        for(int i=0;i<8;++i){
            bar(112+i*4,73+4*(i%2),4,4,cream);
            bar(112+i*4,77-4*(i%2),4,4,dark);
        }
        small(arena?L"STUNT TRAX":circuit?L"CIRCUIT":sprint?L"SPRINT":duel?L"SHOWDOWN":L"CHALLENGE",147,72,229,mint);
        bitmap.text(destination_title(session,id),{112,86,232,103},DT_LEFT|DT_SINGLELINE|DT_END_ELLIPSIS,cream);
        bar(112,104,116,1,RGB(52,86,91));
        if(circuit){
            const auto& c=island.circuits[id-adv::site_count];
            const auto mid=(c.minimum+c.maximum)*.5;
            const auto span=c.maximum-c.minimum;
            const double scale=62./std::max({span.x,span.z,1.});
            const auto project=[&](adv::Point p){
                return POINT{65+LONG(std::round((p.x-mid.x)*scale)),111-LONG(std::round((p.z-mid.z)*scale))};
            };
            for(int width:{5,2}){
                auto pen=CreatePen(PS_SOLID,width,width==5?ink:gold);
                auto old=SelectObject(bitmap.dc,pen);
                for(unsigned i=0;i<c.count;++i){
                    const auto& road=island.roads[c.first+i];
                    const auto a=project(road.a),b=project(road.b);
                    MoveToEx(bitmap.dc,a.x,a.y,nullptr);LineTo(bitmap.dc,b.x,b.y);
                }
                SelectObject(bitmap.dc,old);DeleteObject(pen);
            }
            const auto start=project(c.grid.front().p);
            bar(start.x-4,start.y-4,9,9,ink);bar(start.x-2,start.y-2,5,5,mint);
            small(L"2 laps    /    3 rivals",112,110,230,cream);
            const auto best=session.profile.circuit_best[c.index];
            small(best?L"Best   "+island_time(best):L"First finish   +200 XP",112,125,230,gold);
        }else if(duel){
            const auto event=adv::Event(id-adv::ferry);
            const auto prize=session.profile.event_prize(event);
            bar(43,87,3,51,cream);
            for(int j=0;j<4;++j)for(int i=0;i<6;++i)
                bar(46+7*i,87+7*j,7,7,(i+j)%2?ink:gold);
            small(showdown_time(adv::challenge(event).duration),46,123,98,mint,DT_CENTER);
            small(id==adv::ferry?L"Cross the drawbridge":id==adv::train_start?L"Beat the train across":L"Finish before takeoff",
                  112,110,231,cream);
            small(std::to_wstring(prize.bux)+L" Bux   +"+std::to_wstring(prize.xp)+L" XP",112,125,231,gold);
        }else{
            POINT star[10];
            for(int i=0;i<10;++i){
                const double a=i*.62831853,r=i%2?14.:31.;
                star[i]={65+LONG(std::round(r*std::sin(a))),111-LONG(std::round(r*std::cos(a)))};
            }
            SelectObject(bitmap.dc,GetStockObject(DC_BRUSH));SetDCBrushColor(bitmap.dc,gold);
            SelectObject(bitmap.dc,GetStockObject(DC_PEN));SetDCPenColor(bitmap.dc,cream);
            Polygon(bitmap.dc,star,10);
            constexpr const wchar_t* goals[]{L"Collect all 4 stars",L"Pass all 4 gates",L"Reach Harbor Motors"};
            small(arena?L"Collect the stars":sprint?L"8 gates    /    3 rivals":goals[id-adv::quarry],112,110,231,cream);
            small(arena?L"Beat your best score":sprint?L"Point to point":L"Race the clock",112,125,231,gold);
        }
        bar(26,154,204,2,dark);bar(26,154,int(204*std::clamp(1.-briefing/2.,0.,1.)),2,mint);
    }else{
        const bool flash=tick%adv::hz<adv::hz/2;
        const auto color=flash?gold:mint;
        bar(24,12,208,22,ink);bar(24,12,3,22,color);
        bitmap.text(destination_title(session,*ready),{32,16,146,31},DT_LEFT|DT_SINGLELINE|DT_END_ELLIPSIS,cream);
        bar(147,15,81,16,flash?color:dark);
        bitmap.compact_text(L"ENTER / A    START",{147,18,228,30},center,flash?ink:color);
    }
    bitmap.overlay(layer);
}
