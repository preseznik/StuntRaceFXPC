void social_hud(Renderer& renderer){
    using Mode=adv::SocialMode;
    const auto& r=party->social;
    const auto seat=party->seat(),me=1u<<seat;
    constexpr auto ink=RGB(10,26,40),red=RGB(255,106,108);
    bitmap.clear();
    if(bitmap.scale>1)bitmap.panel(27,6,202,48,5,ink);
    else bar(27,6,202,48,ink);
    const auto players=[](unsigned mask){
        std::wstring names;
        for(unsigned i=0;i<adv::Party::slots;++i)if(mask&(1u<<i))names+=L"P"+std::to_wstring(i+1)+L" ";
        return names;
    };
    const auto clock=r.result?L"FINISH":r.ticks<r.countdown?
        L"Start "+std::to_wstring((r.countdown-r.ticks+adv::hz-1)/adv::hz):island_time(r.remaining()+adv::hz-1);
    small(social_names[unsigned(r.mode)],35,9,176,gold);
    small(clock,161,9,220,mint,DT_RIGHT);
    std::wstring goal;
    switch(r.mode){
    case Mode::skill:goal=r.marked?island_text(adv::challenges[r.marked-1].name):L"Bank the best skill chain";break;
    case Mode::crew:{
        unsigned sum=0;
        for(auto score:r.scores)sum+=score;
        goal=L"All bank   "+std::to_wstring(sum)+L" / "+std::to_wstring(party->size()*r.quota);break;
    }
    case Mode::race:goal=L"First to the GPS flag wins";break;
    case Mode::convoy:goal=L"Stay near P1   "+std::to_wstring(r.scores[0])+L"%   /   Finish together";break;
    case Mode::hill:goal=!r.marked?L"Hold the circle for 20 s":(r.marked&(r.marked-1))?L"Contested":players(r.marked)+L"holding the hill";break;
    case Mode::infection:goal=(r.marked&me)?L"Infected  /  Tag the others":L"Evade infected drivers";break;
    case Mode::photo:goal=r.scores[0]?L"Hold still  "+std::to_wstring(2-r.scores[0]/adv::hz):L"Park together inside the circle";break;
    case Mode::pursuit:goal=(r.marked&me)?L"Busted":L"Escape the police  /  Avoid full heat";break;
    default:break;
    }
    if(r.result)goal=!r.winners?L"Round lost":r.mode==Mode::photo?L"Group photo":r.winners==r.members?
        L"Team success":r.mode==Mode::infection && r.winners==1?L"All infected":L"Winner   "+players(r.winners);
    small(goal,32,23,224,cream,DT_CENTER);
    int x=128-24*int(party->size());
    for(unsigned i=0;i<adv::Party::slots;++i)if(r.members&(1u<<i)){
        const bool marked=r.marked&(1u<<i);
        std::wstring value=std::to_wstring(r.scores[i]);
        switch(r.mode){
        case Mode::convoy:case Mode::photo:value=r.ticks<=r.countdown?L"-":marked?L"OK":L"OUT";break;
        case Mode::infection:value=marked?L"TAG":L"OK";break;
        case Mode::hill:value=std::to_wstring(r.scores[i]/adv::hz)+L"s";break;
        case Mode::pursuit:value=marked?L"OUT":std::to_wstring(100*r.scores[i]/r.capture)+L"%";break;
        case Mode::race:{
            const auto dest=adv::unpack_pin(r.goal).value_or(adv::Point{});
            const unsigned metres=unsigned(adv::distance(dest,party->drivers[i].pose().p)/90.);
            value=metres>=1000?std::to_wstring(metres/1000)+L"km":std::to_wstring(metres)+L"m";
            break;
        }
        default:break;
        }
        const auto color=marked && (r.mode==Mode::infection || r.mode==Mode::pursuit)?red:party_color[i];
        small(L"P"+std::to_wstring(i+1)+L" "+value,x,37,x+48,color,DT_CENTER);
        if(i==seat)bar(x+6,50,36,1,color);
        x+=48;
    }
    bitmap.overlay(renderer.pause_panel);
}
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
    const auto& skill=session.skills;
    const bool roaming=!session.race && !session.active && !session.dispatch && !ready && !remaining && !go_ticks;
    const bool party_scores=roaming && party && party->online();
    unsigned shared_id=skill.id;
    bool live=roaming && (skill.id || skill.points || skill.bank_ticks);
    if(party_scores)for(unsigned i=0;i<adv::Party::slots;++i){
        const auto& d=party->drivers[i];
        if(i==party->seat() || !d.level || d.event || (!d.chain && !d.challenge_id))continue;
        live=true;
        if(!shared_id && !skill.points && !skill.bank_ticks)shared_id=d.challenge_id;
    }
    if(!live && !session.race && !session.sprint && !session.pursuit && !ready && !remaining && !go_ticks && !drafting){
        layer.clear();return;
    }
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
        if(!live && !session.race && !session.sprint && !session.pursuit && !ready){bitmap.overlay(layer);return;}
    }
    if(live){
        int y=6;
        const auto panel=[&](int h,COLORREF color){
            if(bitmap.scale>1)bitmap.panel(45,y,166,h,4,ink);
            else bar(45,y,166,h,ink);
            bar(45,y+3,2,h-6,color);
        };
        if(skill.id){
            const auto& spot=skill.spot();
            const auto color=challenge_color(spot,skill.score);
            const auto rank=spot.medals(skill.score);
            const auto unit=challenge_unit(spot);
            panel(28,color);
            small(island_text(spot.name),51,y+2,148,cream);
            small(std::to_wstring(skill.score)+unit,146,y+2,205,color,DT_RIGHT);
            std::wstring detail;
            if(skill.result_ticks){
                detail=rank?medals[rank]:L"Finish";
                if(skill.record)detail+=L"   PB";
                if(skill.earned)detail+=L"   +"+std::to_wstring(25*skill.earned)+L" XP   +"+std::to_wstring(50*skill.earned)+L" Bux";
                else detail+=L"   Best "+std::to_wstring(session.profile.records[skill.id-1])+unit;
            }else if(rank==3)detail=L"Gold pace";
            else detail=std::wstring(medals[rank+1])+L"   "+std::to_wstring(spot.targets[rank])+unit;
            small(detail,51,y+14,206,mint);
            y+=30;
        }
        if(skill.points){
            panel(17,gold);
            const auto mult=skill.multiplier();
            small(island_text(skill.trick),51,y+2,138,cream);
            small(std::to_wstring(skill.points)+L"  x"+std::to_wstring(mult/2)+(mult%2?L".5":L".0"),131,y+2,205,gold,DT_RIGHT);
            bar(49,y+15,158-int(158*std::min(skill.idle,3*adv::hz)/(3*adv::hz)),2,gold);
            y+=19;
        }else if(skill.bank_ticks){
            panel(17,mint);
            auto text=L"Banked "+std::to_wstring(skill.banked)+L"   +"+std::to_wstring(skill.xp)+L" XP";
            if(skill.bux)text+=L"   +"+std::to_wstring(skill.bux)+L" Bux";
            small(text,50,y+2,206,mint,DT_CENTER);
            y+=19;
        }
        if(party_scores){
            std::wstring row;
            for(unsigned i=0;i<adv::Party::slots;++i){
                const auto& other=party->drivers[i];
                if(i==party->seat() || !other.level || other.event)continue;
                const bool same=shared_id && other.challenge_id==shared_id;
                const auto value=shared_id?(same?other.score:other.records[shared_id-1]):other.chain;
                if(!value)continue;
                row+=L" P"+std::to_wstring(i+1)+(shared_id?(same?L" ":L" PB "):(other.banked?L" +":L" "))+std::to_wstring(value);
            }
            if(!row.empty()){
                if(y==6){
                    const auto title=shared_id?island_text(adv::challenges[shared_id-1].name):L"Skill chain";
                    panel(26,cream);small(L"LAN   "+title,49,y+1,207,mint,DT_CENTER);y+=10;
                }else panel(15,cream);
                small(row,49,y+1,207,cream,DT_CENTER);
            }
        }
        bitmap.overlay(layer);return;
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
            const auto e=*session.active;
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
                const auto name=e==adv::ferry_dash?L"FERRY":e==adv::jet_dash?L"JET":e==adv::train_dash?L"TRAIN":
                    e==adv::avalanche?L"SNOW":e==adv::eruption?L"LAVA":L"RIVAL";
                meter(10,L"YOU",duel->progress,mint);
                if(e==adv::delivery)meter(22,L"LOAD",duel->cargo/100.,duel->cargo<=35?red:gold);
                else meter(22,name,session.chase_progress(),gold);
                if(session.island.gates[e].size()>1){
                    bar(105,37,46,13,ink);
                    small(std::to_wstring(session.gate+1)+L" / "+std::to_wstring(session.island.gates[e].size()),105,38,151,cream,DT_CENTER);
                }
            }
        }else{
            counter(8,L"POS",race?race->place:session.sprint->place,4,gold);
            if(race)counter(182,L"LAP",race->lap(session.island.circuits[race->id]),2,mint);
            else counter(182,L"GATE",session.gate+1,unsigned(session.island.gates[*session.active].size()),mint);
        }
        if(duel?session.pursuit_finished():race?race->finished:session.sprint->finished){
            const auto animation=duel?duel->finish_ticks:race?race->finish_ticks:session.sprint->finish_ticks;
            const auto title=duel?(duel->won?L"YOU WIN!":L"FAILED"):L"FINISH!";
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
            const auto ticks=race?race->ticks:session.elapsed;
            const auto id=race?adv::site_count+race->id:adv::ferry+unsigned(*session.active);
            constexpr const wchar_t* medals[]{L"",L"BRONZE  ",L"SILVER  ",L"GOLD  "};
            const std::wstring medal=duel && !duel->won?L"":medals[session.medal(id,ticks)];
            small(medal+(duel?showdown_time(ticks):island_time(ticks)),x,y+25,x+192,mint,DT_CENTER);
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
        const bool sprint=(id>=adv::sound_start && id<=adv::cinder_start) || id==adv::snow_start || id==adv::finale_start;
        const bool mission=id>=adv::avalanche_start && id<=adv::last_event_site;
        const bool duel=mission || id==adv::ferry || id==adv::train_start || id==adv::jet_start;
        const bool arena=id>=arena_destination,circuit=!arena && id>=adv::site_count;
        if(bitmap.scale>1){bitmap.panel(19,60,218,101,7,ink);bitmap.panel(26,71,79,80,5,dark);}
        else {bar(19,63,218,98,ink);bar(23,60,210,3,gold);bar(26,71,79,80,dark);}
        for(int i=0;i<8;++i){
            bar(112+i*4,73+4*(i%2),4,4,cream);
            bar(112+i*4,77-4*(i%2),4,4,dark);
        }
        std::wstring kind=arena?L"STUNT TRAX":circuit?L"CIRCUIT":sprint?L"SPRINT":mission?L"MISSION":duel?L"SHOWDOWN":L"CHALLENGE";
        if(circuit || sprint || duel)kind+=std::wstring(L"   /   ")+adv::difficulties[unsigned(session.difficulty)];
        small(kind,147,72,231,mint);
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
            small(showdown_time(session.deadline(event)),35,123,98,mint,DT_CENTER);
            const auto task=id==adv::ferry?L"Cross the drawbridge":id==adv::train_start?L"Beat 3 crossings":
                id==adv::jet_start?L"Jump the runway ramp":event==adv::avalanche?L"Outrun the snow":
                event==adv::eruption?L"Escape the lava":event==adv::delivery?L"Protect the cargo":L"Beat the rival";
            small(task,112,110,231,cream);
            const int bonus=session.difficulty==adv::Difficulty::expert?200:0;
            small(std::to_wstring(prize.bux+bonus)+L" Bux   +"+std::to_wstring(prize.xp+bonus/2)+L" XP",112,125,231,gold);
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
            small(arena?L"Collect the stars":sprint?std::to_wstring(island.gates[id-adv::ferry].size())+L" gates   /   3 rivals":goals[id-adv::quarry],112,110,231,cream);
            small(arena?L"Beat your best score":id==adv::finale_start?L"Island finale":id==adv::snow_start?L"Snow rally":sprint?L"Point to point":L"Race the clock",112,125,231,gold);
        }
        if(!arena){
            const auto gold_time=island.gold_time(id);
            small(L"Gold "+showdown_time(gold_time)+L"   /   Silver "+showdown_time(gold_time*5/4),112,141,231,mint);
        }
        bar(26,154,204,2,dark);bar(26,154,int(204*std::clamp(1.-briefing/2.,0.,1.)),2,mint);
    }else{
        const bool flash=tick%adv::hz<adv::hz/2;
        const auto color=flash?gold:mint;
        bar(24,12,208,22,ink);bar(24,12,3,22,color);
        bitmap.text(destination_title(session,*ready),{32,16,146,31},DT_LEFT|DT_SINGLELINE|DT_END_ELLIPSIS,cream);
        bar(147,15,81,16,flash?color:dark);
        if(*ready<arena_destination && (*ready==adv::ferry || *ready>=adv::sound_start)){
            bar(49,34,158,17,ink);
            const std::wstring mode=adv::difficulties[unsigned(session.difficulty)];
            const auto extra=session.difficulty==adv::Difficulty::expert?200:session.difficulty==adv::Difficulty::standard?100:50;
            const bool field=*ready>=adv::site_count || (*ready>=adv::sound_start && *ready<=adv::cinder_start) ||
                             *ready==adv::snow_start || *ready==adv::finale_start;
            const auto reward=field || extra==200?L"   Win +"+std::to_wstring(extra)+L" Bux":std::wstring{};
            small(L"<  "+mode+L"  >"+reward,49,37,207,mint,DT_CENTER);
        }
        bitmap.compact_text(L"ENTER / A    START",{147,18,228,30},center,flash?ink:color);
    }
    bitmap.overlay(layer);
}
