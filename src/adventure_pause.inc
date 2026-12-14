#include "adventure_pause_art.inc"
struct IslandPause {
    enum Action { none, resume, style, classic, music, wheel, party, atlas, reset, leave, route };
    enum Page { home, profile, events, settings };
    Page page=home,focus=events;
    struct Entry {
        unsigned destination,record;
        std::wstring name,kind;
        adv::Prize prize;
        bool flight() const {return destination>=adv::Party::first_job;}
        bool circuit() const {return destination>=adv::site_count && !flight();}
        unsigned job() const {return destination-adv::Party::first_job;}
        unsigned goal() const {return flight()?dealer_destination+1:destination;}
    };
    std::vector<Entry> recommended,completed;
    bool history=false;
    unsigned cursor=0;
    const auto& list() const {return history?completed:recommended;}
    const Entry* selected() const {return cursor<list().size()?&list()[cursor]:nullptr;}
    void open(const adv::Profile& p){
        page=home;focus=events;row=style;skip=history=false;cursor=0;
        recommended.clear();completed.clear();
        const auto add=[&](Entry e,bool unlocked){
            if(e.record)completed.push_back(e);
            if(unlocked && (!e.record || (e.flight() && e.record<3)))recommended.push_back(std::move(e));
        };
        // Lead with the next circuit at this level, then mix in island and air events.
        const auto circuit=[&](unsigned i){
            add({adv::site_count+i,p.circuit_best[i],adv::circuit_title(i),L"Circuit race",p.circuit_prize(i,1)},
                p.level()>=1+i/3);
        };
        unsigned next=0;
        while(next<adv::circuit_count && recommended.empty())circuit(next++);
        for(unsigned i=0;i<adv::job_count;++i){
            const auto model=adv::job_vehicle(adv::Job(i));
            add({adv::Party::first_job+i,p.jobs[i],island_text(adv::job_names[i]),
                 model==adv::helicopter?L"Airflap mission":L"Solar Tern mission",
                 adv::job_prize(std::min(2u,p.jobs[i]))},p.owns(model));
        }
        for(unsigned i=0;i<adv::event_count;++i){
            const auto e=adv::Event(i);
            add({adv::ferry+i,p.best[i],island_text(adv::event_names[i]),
                 adv::showcase(e)?L"Showdown":e>=adv::sound_sprint?L"Point to point":L"Time trial",p.event_prize(e)},p.unlocked(e));
        }
        for(;next<adv::circuit_count;++next)circuit(next);
        const auto first=std::ranges::find(recommended,p.next_race(),&Entry::destination);
        if(first!=recommended.end())std::rotate(recommended.begin(),first,first+1);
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
            if(edge&0x0330){history=!history;cursor=0;}
            if(!list().empty()){
                const auto n=unsigned(list().size());
                if(edge&0x0c00)cursor=(cursor+(edge&0x0400?1:n-1))%n;
                if(confirm && free_drive && !recovering)return route;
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
                item(party,L"LAN party",online?L"Leave":L"Host / Join");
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
            option(party,L"LAN party",online?L"Leave":L"Host / Join");
        }
        option(atlas,L"Island map",L">");
        if(!recovering)option(reset,L"Reset vehicle");
        option(leave,free_drive?L"Leave island":L"Leave event");
        bar(43,201,170,1,slate);
        art.compact_text(L"Enter / A   Select      Esc / B   Back",{40,203,216,214},DT_CENTER|DT_SINGLELINE,mint);
        art.overlay(host.presenter->pause_panel);
    }
};
