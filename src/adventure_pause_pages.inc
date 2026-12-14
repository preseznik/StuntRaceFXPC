// Layout shared by the two cartridge looks and the widescreen Remastered HUD.
    static std::wstring number(unsigned value){
        auto text=std::to_wstring(value);
        for(int i=int(text.size())-3;i>0;i-=3)text.insert(i,L",");
        return text;
    }
    void driver_card(IslandPauseArt& a,const adv::Profile& p,bool active) const {
        const auto level=p.level(),next=p.next_level_xp(),base=p.level_base_xp();
        const auto vehicles=std::popcount(unsigned(p.owned))+std::popcount(p.fleet);
        a.card(7,26,79,170,active);
        a.label(L"PROFILE",12,39,68,16,a.paper,true);
        a.picture(a.car,10,50,73,73);
        a.label(L"LEVEL "+number(level),11,133,28,12,a.paper,true);
        a.label(number(p.xp)+(next?L" / "+number(next):L"")+L" XP",39,133,43,9,a.paper,false,DT_RIGHT);
        a.bar(12,141,69,4,a.line);
        a.bar(12,141,next?int(69*(p.xp-base)/(next-base)):69,4,a.mint);
        a.coin(16,157);
        a.label(number(p.credits)+L" Bux",23,156,58,14,a.gold,true);
        a.bar(12,167,69,1,a.line);
        a.icon(L'\uE804',17,175,10,a.mint);
        a.label(L"Vehicles",24,175,36,9,a.paper);
        a.label(number(vehicles)+L" / 8",60,175,21,9,a.paper,false,DT_RIGHT);
        a.icon(L'\uE80F',17,187,10,a.mint);
        a.label(L"Garages",24,187,36,9,a.paper);
        a.label(number(std::popcount(p.garages))+L" / "+number(adv::homes.size()),60,187,21,9,a.paper,false,DT_RIGHT);
    }
    void draw_home(IslandPauseArt& a,const adv::Profile& p) const {
        driver_card(a,p,focus==profile);
        a.card(88,26,161,120,focus==events);
        a.picture(a.feature,91,29,155,114);
        a.flag(95,42,3);
        a.label(L"EVENTS",111,47,54,20,a.paper,true);
        a.label(L"RECOMMENDED NEXT",95,74,69,9,a.mint,true);
        a.label(recommended.empty()?L"No new events":recommended.front().name,95,88,70,15,a.paper,true);
        a.bar(95,100,54,1,a.line);
        a.label(L"Completed",95,112,46,12,a.paper,true);
        a.icon(L'\uE73E',145,112,11,a.mint);
        a.label(number(completed.size()),152,112,17,12,a.paper,true);
        a.card(88,150,161,46,focus==settings);
        for(int i=0;i<2;++i){
            const int x=175+i*9;
            POINT stripe[]{{x,193},{x+17,153},{x+23,153},{x+6,193}};
            SetDCBrushColor(a.dc,a.n64?a.line:RGB(6,76,88));Polygon(a.dc,stripe,4);
        }
        a.icon(L'\uE713',102,173,20,a.mint);
        a.label(L"SETTINGS",114,172,66,18,a.paper,true);
        a.icon(L'\uE76C',239,173,12,a.paper);
    }
    void draw_stats(IslandPauseArt& a,const adv::Profile& p) const {
        driver_card(a,p,false);
        a.card(88,26,161,170,true);
        a.label(L"ISLAND RECORD",97,44,138,17,a.paper,true);
        const auto count=[](const auto& times){
            return number(unsigned(std::ranges::count_if(times,[](unsigned t){return t!=0;})))+L" / "+number(times.size());
        };
        int y=69;
        const auto stat=[&](const wchar_t* name,std::wstring value){
            a.bar(97,y-11,142,1,a.line);
            a.label(name,97,y,86,11,a.paper);
            a.label(value,183,y,56,11,a.mint,true,DT_RIGHT);
            y+=21;
        };
        stat(L"Circuits completed",count(p.circuit_best));
        stat(L"Island events",count(p.best));
        stat(L"Air missions",count(p.jobs));
        stat(L"Collectibles",number(std::popcount(p.found))+L" / "+number(adv::pickups.size()));
        stat(L"Places visited",number(std::popcount(unsigned(p.discovered)))+L" / "+number(adv::site_count));
        stat(L"Home garage",island_text(adv::homes[p.home].name));
    }
    void draw_events(IslandPauseArt& a,const adv::Session& s) const {
        a.label(L"LB",12,36,20,10,a.paper,true,DT_CENTER);
        a.label(L"RB",224,36,20,10,a.paper,true,DT_CENTER);
        a.card(34,26,99,20,false,history?a.ink:a.mint);
        a.card(134,26,88,20,false,history?a.mint:a.ink);
        a.label(L"Recommended next",37,36,93,12,history?a.paper:a.ink,true,DT_CENTER);
        a.label(L"Completed  "+number(completed.size()),137,36,82,12,history?a.ink:a.paper,true,DT_CENTER);
        const auto* detail=selected();
        if(!detail){
            a.card(7,53,242,143,false);
            a.picture(a.coast,10,56,236,96);
            a.label(history?L"No completed events yet":L"No new events",14,167,228,14,a.paper,true,DT_CENTER);
            a.label(history?L"Finish an event to see your record here.":L"Try a replay or unlock another vehicle.",14,183,228,10,a.mint,false,DT_CENTER);
            return;
        }
        const unsigned total=unsigned(list().size()),first=std::min(cursor?cursor-1:0,total>3?total-3:0);
        for(unsigned i=first;i<std::min(total,first+3);++i){
            const auto& e=list()[i];
            const int y=53+49*(i-first);
            a.card(7,y,94,45,i==cursor);
            if(e.flight() && e.job()<adv::rescue_count)a.airflap(19,y+22);
            else if(e.flight())a.icon(L'\uE709',19,y+22,15,a.gold);
            else if(e.destination<adv::ferry+unsigned(adv::sound_sprint))a.icon(L'\uE916',19,y+22,15,a.mint);
            else a.flag(13,y+17,3);
            a.bar(29,y+11,1,23,a.line);
            a.label(e.name,33,y+17,63,13,a.paper,true);
            a.label(e.kind,33,y+31,63,10,a.mint);
        }
        const auto& e=*detail;
        a.card(103,53,146,143,false);
        a.picture(a.coast,105,55,142,80);
        std::wstring place,description;
        if(e.flight()){
            place=L"Vale Airport";
            description=e.kind+L"    /    Tier "+number(1+std::min(2u,e.record));
        }else if(e.circuit()){
            const auto& circuit=s.island.circuits[e.destination-adv::site_count];
            place=adv::region_names[s.island.district(circuit.parking())];
            description=L"Circuit race   /   Win reward";
        }else{
            place=island_text(adv::site_names[e.destination]);
            constexpr const wchar_t* goals[]{L"Cross the bridge before the ferry.",L"Collect the quarry stars.",
                L"Follow the gates down Pine Ridge.",L"Race back to Harbor Motors.",L"Race along the coast to the finish.",
                L"Race through the orchards.",L"Race across Basalt Ridge.",
                L"Beat the train to the crossing.",L"Reach the line before takeoff."};
            description=goals[e.destination-adv::ferry];
        }
        if(history)description=e.flight()?L"Missions flown   "+number(e.record):L"Best   "+island_time(e.record)+(e.circuit()?L"   /   Win reward":L"");
        a.icon(L'\uE707',113,137,9,a.mint);
        a.label(place,119,137,92,10,a.mint,true);
        a.label(number(cursor+1)+L" / "+number(total),211,137,30,9,a.paper,false,DT_RIGHT);
        a.label(e.name,110,150,132,17,a.paper,true);
        a.label(description,110,165,132,10,a.paper);
        a.coin(115,182);
        a.label(number(e.prize.bux)+L" Bux",123,181,54,13,a.gold,true);
        a.icon(L'\uE735',182,182,11,a.mint);
        a.label(number(e.prize.xp)+L" XP",190,181,49,13,a.mint,true);
    }
    void draw(GameHost& host,const adv::Session& s,const adv::Drive& drive,const adv::Party& party) const {
        const bool free_drive=!s.race && !s.active && !s.dispatch;
        const bool busy=drive.rescue() || s.dispatch;
        if(page==settings){
            draw_settings(host,free_drive,busy,party.online());return;
        }
        IslandPauseArt a(host.look);
        a.label(L"ADVENTURE",8,11,56,14,a.paper,true,DT_RIGHT);
        a.label(L"TRAX //",65,11,38,14,a.mint,true);
        a.bar(104,6,1,11,a.paper);
        a.label(page==events?L"EVENTS":page==home?L"PAUSED":L"PROFILE",110,11,50,11,a.paper,true);
        a.label(adv::region_names[s.island.district(drive.position())],163,11,85,11,a.paper,true,DT_RIGHT);
        std::wstring action=L"Select";
        if(page==home)draw_home(a,s.profile);
        if(page==profile){draw_stats(a,s.profile);action=L"Completed";}
        if(page==events){
            draw_events(a,s);
            const auto* e=selected();
            action=L"Set GPS route";
            if(e && e->flight()){
                const auto model=adv::job_vehicle(adv::Job(e->job()));
                action=drive.craft() && drive.craft()->item==model?
                    (party.online() && !party.leader()?L"Host starts":L"Start mission"):L"GPS to airport";
            }
            if(!e || !free_drive || busy)action.clear();
        }
        a.label(page==profile?L"":L"Arrows / D-pad",11,209,71,10,a.paper,false,DT_RIGHT);
        if(!action.empty()){
            a.shape(88,203,10,13,a.mint,3);
            a.label(L"A",88,209,10,10,a.ink,true,DT_CENTER);
            a.label(L"Enter  "+action,101,209,77,10,a.paper);
        }
        a.shape(179,203,10,13,RGB(255,111,102),3);
        a.label(L"B",179,209,10,10,a.ink,true,DT_CENTER);
        a.label(page==home?L"Esc   Resume":L"Esc   Back",192,209,57,10,a.paper);
        a.finish(*host.presenter);
    }
