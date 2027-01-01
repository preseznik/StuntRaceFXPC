#include "adventure_pause_art.inc"
struct IslandPause {
    enum Action { none, resume, style, classic, music, wheel, party, atlas, reset, leave, route, launch, disconnect };
    enum Page { home, profile, events, settings, activities };
    Page page=home,focus=events;
    struct Entry {
        unsigned destination,record;
        std::wstring name,kind;
        adv::Prize prize;
        bool locked{};
        bool skill() const {return destination>=challenge_destination;}
        bool flight() const {return destination>=adv::Party::first_job && !skill();}
        unsigned challenge() const {return destination-challenge_destination;}
        bool cleared() const {return skill()?adv::challenges[challenge()].medals(record)>0:record!=0;}
        bool circuit() const {return destination>=adv::site_count && !flight() && !skill();}
        unsigned job() const {return destination-adv::Party::first_job;}
        unsigned goal() const {return flight()?dealer_destination+1:destination;}
    };
    std::vector<Entry> recommended,completed,series;
    bool cups=false;
    bool history=false;
    unsigned cursor=0;
    const auto& list() const {return cups?series:history?completed:recommended;}
    const Entry* selected() const {return cursor<list().size()?&list()[cursor]:nullptr;}
    void open(const adv::Profile& p,const adv::Island& map,adv::Point position,unsigned ride){
        page=home;focus=events;row=style;skip=history=false;cursor=0;
        cups=false;recommended.clear();completed.clear();series.clear();
        std::vector<Entry> catalog;
        const auto flying=adv::offers[ride].dealer==adv::Dealer::airport;
        const auto add=[&](Entry e,bool unlocked){
            e.locked=!unlocked;
            catalog.push_back(e);
            if(e.cleared())completed.push_back(e);
            if(unlocked && (!e.cleared() || (e.flight() && e.record<3)))recommended.push_back(std::move(e));
        };
        for(unsigned i=0;i<adv::circuit_count;++i){
            add({adv::site_count+i,p.circuit_best[i],adv::circuit_title(i),L"Circuit race",p.circuit_prize(i,1)},
                p.level()>=1+i/3);
        }
        for(unsigned i=0;i<adv::job_count;++i){
            const auto model=adv::job_vehicle(adv::Job(i));
            add({adv::Party::first_job+i,p.jobs[i],island_text(adv::job_names[i]),
                 model==adv::helicopter?L"Airflap mission":L"Solar Tern mission",
                 adv::job_prize(std::min(2u,p.jobs[i]))},p.owns(model));
        }
        for(unsigned i=0;i<adv::event_count;++i){
            const auto e=adv::Event(i);
            add({adv::ferry+i,p.best[i],island_text(adv::event_names[i]),
                 adv::roaming(e)?L"Roaming rival":e==adv::delivery?L"Fragile delivery":adv::mission(e)?L"Escape":
                 adv::showcase(e)?L"Showdown":e>=adv::sound_sprint?L"Point to point":L"Time trial",p.event_prize(e)},p.unlocked(e));
        }
        const bool aircraft=p.owns(adv::tern) || p.owns(adv::solar_tern) || p.owns(adv::helicopter);
        for(unsigned i=0;i<adv::challenges.size();++i){
            const auto& c=adv::challenges[i];
            using Kind=adv::ChallengeKind;
            const auto kind=c.kind==Kind::drift?L"Drift":c.kind==Kind::jump?L"Jump":c.kind==Kind::flight?L"Air speed":L"Speed";
            const auto left=3-c.medals(p.records[i]);
            add({challenge_destination+i,p.records[i],island_text(c.name),kind,{int(50*left),25*left}},
                c.kind!=Kind::flight || aircraft);
        }
        const auto by_id=[&](unsigned dest)->const Entry&{
            return *std::ranges::find(catalog,dest,&Entry::destination);
        };
        for(const auto& cup:adv::championships)for(auto r:cup.rounds){
            const unsigned first=r.kind==adv::Round::circuit?unsigned(adv::site_count):
                                 r.kind==adv::Round::skill?challenge_destination:unsigned(adv::ferry);
            series.push_back(by_id(first+r.id));
        }
        series.push_back(by_id(adv::finale_start));
        // A half-finished cup and the current vehicle can outweigh a small detour.
        const auto cost=[&](const Entry& e){
            if(e.destination==adv::finale_start)return -1e8;
            if(e.destination==adv::site_count && !p.xp && !flying)return -1e7;
            if(e.flight())return ride==adv::job_vehicle(adv::Job(e.job()))?-1e6+double(e.record)*40000:
                adv::distance(position,adv::vendors[2].bay)+90000.;
            const auto point=e.skill()?adv::challenges[e.challenge()].start:e.circuit()?
                map.circuits[e.destination-adv::site_count].parking():map.sites[e.destination];
            double rank=adv::distance(position,point);
            if(e.skill()){
                const auto kind=adv::challenges[e.challenge()].kind;
                if(kind==adv::ChallengeKind::flight)rank+=flying?-120000.:140000.;
                if(kind==adv::ChallengeKind::jump && adv::chassis(ride)==adv::four_wd)rank-=65000.;
                if(kind==adv::ChallengeKind::drift && adv::chassis(ride)==adv::f_type)rank-=65000.;
            }
            const auto it=std::ranges::find(series,e.destination,&Entry::destination);
            if(it!=series.end())rank-=30000.+85000.*p.rounds(adv::Cup((it-series.begin())/2));
            return rank;
        };
        std::stable_sort(recommended.begin(),recommended.end(),[&](const Entry& a,const Entry& b){return cost(a)<cost(b);});
    }
    Action row=style;
    bool skip=false,music_on=true;
    unsigned song=0;
    // These arrangements use the Easy Ride instruments. Keep the engine and effects live.
    static constexpr std::array songs{srf::CourseId::easy_ride,srf::CourseId::sky_ramp,
                                       srf::CourseId::lake_side,srf::CourseId::kings_forest};
    Action update(GameHost& host,unsigned edge,bool free_drive,bool recovering,
                  const srf::Rom& rom,srf::AudioDevice* audio){
        const auto enabled=[&](Action a){
            if(a==classic)return host.can_toggle_classic();
            if(a==party || a==wheel)return free_drive && !recovering;
            return a!=reset || !recovering;
        };
        if(!enabled(row))row=style;
        if(edge&0x4080){
            if(page==home)return resume;
            page=home;return none;
        }
        const bool confirm=edge&0x9000;
        if(page==activities)return social_input(edge,confirm);
        if((edge&0x2000) && enabled(party))return party;
        if((edge&0x0040) && enabled(classic)){host.switch_style(host.look,true);return style;}
        if(page==home){
            if(edge&0x0200)focus=profile;
            if(edge&0x0100)focus=events;
            if(edge&0x0400)focus=settings;
            if(edge&0x0800)focus=events;
            if(confirm){
                page=focus;row=style;skip=false;
                history=recommended.empty() && !completed.empty();cursor=0;
            }
            return none;
        }
        if(page==profile){
            if(confirm){page=events;focus=events;history=true;cursor=0;}
            return none;
        }
        if(page==events){
            if(edge&0x0330){
                const unsigned tab=cups?2:history?1:0;
                const auto next=(tab+((edge&0x0110)?1:2))%3;
                history=next==1;cups=next==2;cursor=0;
            }
            if(!list().empty()){
                const auto n=unsigned(list().size());
                if(edge&0x0c00)cursor=(cursor+(edge&0x0400?1:n-1))%n;
                if(confirm && free_drive && !recovering && !selected()->locked)return route;
            }
            return none;
        }
        if(edge&0x0c00){
            do{row=Action(1+(int(row)-1+(edge&0x0400?1:leave-1))%leave);}while(!enabled(row));
            skip=false;
        }
        const int dir=edge&0x0100?1:edge&0x0200?-1:0;
        if(row==classic && (dir || confirm) && enabled(classic)){
            host.switch_style(host.look,true);return style;
        }
        if(row==style && (dir || confirm)){
            host.switch_style(RaceLook((int(host.look)+(dir<0?2:1))%3));return style;
        }
        if(row==music){
            if(dir)skip=!skip;
            if(confirm){
                if(skip){
                    song=(song+1)%songs.size();
                    if(audio){
                        auto bank=srf::extract_course_audio(rom,songs[song]);
                        audio->play_music({bank.music_base,std::move(bank.music)});
                    }
                }else music_on=!music_on;
                if(audio)audio->update({},false,false,false,music_on);
            }
            return none;
        }
        return confirm?row:none;
    }
    unsigned activity=1,spot=0,skill=0;
    std::wstring party_note;
    Action social_input(unsigned edge,bool confirm){
        using Mode=adv::SocialMode;
        constexpr unsigned count=unsigned(Mode::pursuit)+1;
        if(edge&0xf00)party_note.clear();
        if(edge&0xc00)activity=(activity+(edge&0x400?1:count-1))%count;
        if(edge&0x300){
            const auto cycle=[&](unsigned& value,unsigned n){value=(value+(edge&0x100?1:n-1))%n;};
            if(Mode(activity)==Mode::photo)cycle(spot,1+adv::sightlines.size());
            if(Mode(activity)==Mode::skill){
                do{cycle(skill,1+adv::challenges.size());}
                while(skill && adv::challenges[skill-1].kind==adv::ChallengeKind::flight);
            }
        }
        return !confirm?none:activity?launch:disconnect;
    }
    void launch_activity(adv::Session& s,adv::Party& lan){
        const auto mode=adv::SocialMode(activity);
        std::optional<adv::Point> goal;
        if(mode==adv::SocialMode::photo){
            if(spot)goal=s.island.sites[adv::harbor_view+spot-1];
        }else if(guiding(s,s.waypoint))goal=island_goal(s,s.waypoint);
        party_note.clear();
        if(const auto error=lan.start_social(mode,goal,skill))party_note=island_text(error);
    }
    void draw_activities(IslandPauseArt& a,const adv::Party& lan) const {
        using Mode=adv::SocialMode;
        constexpr const wchar_t* rules[][2]{
            {L"Return to solo driving.",L"Your career stays on this PC."},
            {L"Follow P1 within 80 m.",L"Fill the meter and arrive together."},
            {L"Race to the host's GPS pin.",L"First within 15 m wins."},
            {L"Bank the largest skill chain.",L"Or pick a roadside challenge."},
            {L"Bank 500 points per driver.",L"Everyone must contribute."},
            {L"Park within 20 m for 2 seconds.",L"Each PC saves a group photo."},
            {L"Hold the host's 45 m circle.",L"20 seconds uncontested wins."},
            {L"P1 starts infected. Tag cars",L"to spread it. Survive 90 seconds."},
            {L"Lose the police for 60 seconds.",L"3 seconds up close fills your heat."}
        };
        static_assert(std::size(rules)==std::size(social_names));
        const auto mode=Mode(activity);
        for(unsigned row=0;row<std::size(social_names);++row){
            const auto id=(row+1)%std::size(social_names);
            const int y=26+row*19;
            a.card(7,y,94,17,id==activity);
            if(id)a.label(L"0"+number(id),12,y+8,12,10,a.mint,true);
            a.label(id?social_names[id]:lan.leader()?L"End party":L"Leave party",id?27:13,y+8,id?72:81,11,a.paper,true);
        }
        a.card(104,26,145,169,false);
        a.picture(a.coast,106,28,141,64);
        a.label(lan.leader()?L"HOST   /   P1":L"GUEST   /   P"+number(lan.seat()+1),111,101,83,10,a.mint,true);
        a.label(number(lan.size())+L" / 4",194,101,47,10,a.paper,true,DT_RIGHT);
        a.label(activity?social_names[activity]:L"Solo drive",111,117,131,16,a.paper,true);
        for(int i=0;i<2;++i)a.label(rules[activity][i],111,134+12*i,133,10,a.paper);
        std::wstring option;
        if(mode==Mode::photo)option=spot?island_text(adv::site_names[adv::harbor_view+spot-1]):L"Here";
        if(mode==Mode::skill)option=skill?island_text(adv::challenges[skill-1].name):L"Best bank";
        if(!option.empty())a.label(L"<   "+option+L"   >",111,163,131,11,a.gold,true,DT_CENTER);
        else if(mode==Mode::race || mode==Mode::convoy)a.label(L"Select GPS on the island map",111,163,131,10,a.gold);
        a.bar(111,173,131,1,a.line);
        a.label(!party_note.empty()?party_note:!lan.leader()?L"Host chooses the activity":
                lan.size()<2?L"Waiting for a driver":L"All drivers need road vehicles",111,184,131,10,a.mint);
    }
#include "adventure_pause_pages.inc"
    void draw_settings(GameHost& host,bool free_drive,bool recovering,bool online) const {
        ResultBitmap art(host.presenter->modern_ui());
        art.clear();
        if(art.scale>1){
            constexpr auto navy=RGB(10,23,37),slate=RGB(28,48,65),paper=RGB(243,248,251),
                           aqua=RGB(85,235,207),muted=RGB(163,192,203),amber=RGB(255,192,87);
            constexpr auto left=DT_SINGLELINE|DT_VCENTER,right=left|DT_RIGHT,center=left|DT_CENTER;
            const int rows=6+host.can_toggle_classic()+2*(free_drive&&!recovering)-recovering;
            const int top=(224-(rows*16+64))/2;
            art.panel(30,top,196,224-2*top,8,navy);
            art.heading(L"SETTINGS",{43,top+5,146,top+27},paper,15);
            art.compact_text(L"ADVENTURE  TRAX",{126,top+7,196,top+26},right,aqua);
            SelectObject(art.dc,GetStockObject(DC_BRUSH));SelectObject(art.dc,GetStockObject(NULL_PEN));
            for(int i=0;i<3;++i){
                const int x=199+i*5;
                POINT stripes[]{{x,21+top},{x+4,11+top},{x+7,11+top},{x+3,21+top}};
                SetDCBrushColor(art.dc,i==2?amber:aqua);Polygon(art.dc,stripes,4);
            }
            int y=top+31;
            const auto item=[&](Action id,const wchar_t* label,const std::wstring& value=L""){
                const bool active=row==id;
                if(active)art.panel(37,y,182,16,4,aqua);
                art.text(label,{45,y,135,y+16},left,active?navy:paper);
                art.text(value,{106,y,211,y+16},right,active?navy:muted);
                y+=16;
            };
            item(resume,L"Resume");
            constexpr const wchar_t* styles[]{L"‹   SNES   ›",L"‹   N64   ›",L"‹   Remastered   ›"};
            item(style,L"Visual style",styles[unsigned(host.look)]);
            if(host.can_toggle_classic())item(classic,L"Classic",host.classic[unsigned(host.look)]?L"‹   On   ›":L"‹   Off   ›");
            item(music,L"Music");
            for(int i=0;i<2;++i){
                const int x=137+i*39;
                const bool active=row==music && skip==bool(i);
                art.panel(x,y-14,36,12,3,active?navy:row==music?RGB(150,246,225):slate);
                art.compact_text(i?L"Skip":music_on?L"Off":L"On",{x,y-14,x+36,y-2},center,active?amber:row==music?navy:paper);
            }
            for(int i=0;i<5;++i){
                const int h=music_on?3+(i*5)%6:2;
                art.panel(46+3*i,y+9-h,2,h,1,music_on?aqua:muted);
            }
            art.compact_text(music_on?L"Playing    "+island_text(srf::course_definition(songs[song]).name):L"Music muted",
                             {66,y,213,y+13},left,muted);
            y+=14;
            if(free_drive && !recovering){
                item(wheel,L"Vehicle wheel",L"›");
                item(party,L"LAN party",online?L"Activities":L"Host / Join");
            }
            item(atlas,L"Island map",L"›");
            if(!recovering)item(reset,L"Reset vehicle");
            item(leave,free_drive?L"Leave island":L"Leave event");
            art.panel(42,y+2,172,1,0,slate);
            art.compact_text(L"Enter / A    Select           Esc / B    Back",{36,y+3,220,y+18},center,muted);
            art.overlay(host.presenter->pause_panel);return;
        }
        constexpr auto ink=RGB(15,33,43),slate=RGB(31,59,69),cream=RGB(250,238,202),
                       mint=RGB(112,211,182),gold=RGB(255,188,83);
        const auto bar=[&](int x,int y,int w,int h,COLORREF c){
            RECT rect{x,y,x+w,y+h};SetDCBrushColor(art.dc,c);
            FillRect(art.dc,&rect,static_cast<HBRUSH>(GetStockObject(DC_BRUSH)));
        };
        constexpr UINT left=DT_SINGLELINE|DT_LEFT,right=DT_SINGLELINE|DT_RIGHT;
        bar(36,8,184,206,ink);bar(36,8,184,3,mint);
        art.text(L"SETTINGS",{46,15,130,31},left,cream);
        art.compact_text(L"ADVENTURE TRAX",{108,18,210,29},right,mint);
        int y=35;
        const auto option=[&](Action id,const wchar_t* label,const wchar_t* value=L""){
            const bool active=row==id;
            if(active){bar(42,y-1,172,16,mint);bar(42,y-1,3,16,gold);}
            art.text(label,{49,y,205,y+15},left,active?ink:cream);
            art.text(value,{93,y,208,y+15},right,active?ink:gold);
            y+=17;
        };
        option(resume,L"Resume");
        constexpr const wchar_t* styles[]{L"< SNES >",L"< N64 >",L"< Remastered >"};
        option(style,L"Style",styles[unsigned(host.look)]);
        if(host.can_toggle_classic())option(classic,L"Classic",host.classic[unsigned(host.look)]?L"< On >":L"< Off >");
        option(music,L"Music");
        for(int i=0;i<2;++i){
            const int x=129+i*42;
            const bool active=row==music && skip==bool(i);
            if(active)bar(x,y-17,39,14,ink);
            art.text(i?L"Skip":music_on?L"Off":L"On",{x,y-17,x+39,y-2},DT_CENTER|DT_SINGLELINE,
                     active?gold:row==music?ink:cream);
        }
        art.compact_text(music_on?L"Playing   "+island_text(srf::course_definition(songs[song]).name):L"Music muted",
                         {49,y,210,y+12},left,mint);
        y+=13;
        if(free_drive && !recovering){
            option(wheel,L"Vehicle wheel",L">");
            option(party,L"LAN party",online?L"Activities":L"Host / Join");
        }
        option(atlas,L"Island map",L">");
        if(!recovering)option(reset,L"Reset vehicle");
        option(leave,free_drive?L"Leave island":L"Leave event");
        bar(43,201,170,1,slate);
        art.compact_text(L"Enter / A   Select      Esc / B   Back",{40,203,216,214},DT_CENTER|DT_SINGLELINE,mint);
        art.overlay(host.presenter->pause_panel);
    }
};
