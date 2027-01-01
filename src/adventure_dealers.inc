// IslandBoard shares one bitmap with the GPS. Popups use the pause layer so the
// player can still see the building and the stopped vehicle behind the menu.
private:
    static constexpr COLORREF ink=RGB(15,33,43),slate=RGB(35,59,69),muted=RGB(152,175,179);
    void centered(const std::wstring& str,int x,int y,int width,COLORREF color){
        const RECT bounds{x,y,x+width,y+15};
        constexpr auto format=DT_CENTER|DT_SINGLELINE|DT_VCENTER;
        SIZE size{};
        GetTextExtentPoint32W(bitmap.dc,str.c_str(),int(str.size()),&size);
        if(size.cx>width-2)bitmap.compact_text(str,bounds,format,color);
        else bitmap.text(str,bounds,format,color);
    }
    void portrait(adv::Dealer type,int frame){
        const auto cap=accent(type);
        const bool dock=type==adv::Dealer::docks,air=type==adv::Dealer::airport;
        const auto skin=dock?RGB(186,115,78):air?RGB(245,193,137):RGB(226,151,101);
        const auto hair=air?RGB(115,65,50):dock?RGB(227,223,200):RGB(68,47,49);
        const int bob=(frame/6)%2;
        const auto block=[&](int x,int y,int w,int h,COLORREF color){bar(27+3*x,64+3*y+bob,w*3,h*3,color);};
        bar(24,60,69,72,slate);
        for(int j=0;j<6;++j)bar(24,62+j*12,69,2,RGB(41,67,76));
        block(3,18,15,4,cap);block(1,20,19,2,cap);
        block(8,16,5,4,skin);block(9,19,3,2,ink);
        block(4,3,13,12,hair);block(5,6,11,10,skin);
        block(6,15,9,2,skin);block(7,17,7,1,skin);
        block(3,10,2,3,skin);block(16,10,2,3,skin);
        for(int x:{6,12}){
            block(x,8,3,1,hair);
            if(frame%38<2)block(x,11,3,1,ink);
            else{block(x,10,3,2,cream);block(x+1,10,2,2,ink);}
        }
        block(10,12,2,1,RGB(162,83,61));
        if(dock){
            block(6,13,9,3,hair);block(7,16,7,2,hair);
            block(4,2,13,5,cream);block(4,5,13,1,cap);block(8,3,5,2,ink);
        }else if(air){
            block(3,4,4,4,hair);block(6,3,8,4,hair);block(13,4,4,4,hair);
            block(4,4,13,1,ink);
            for(int x:{5,12}){block(x,3,4,3,ink);block(x+1,3,2,2,cap);}
            for(int x:{2,16})block(x,9,3,5,cap);
        }else{
            block(5,1,10,5,cap);block(4,3,13,3,cap);block(6,6,13,1,ink);
            block(9,2,2,3,cream);block(8,3,4,1,cream);
        }
        block(8,14,5,frame%10<4?2:1,ink);
        if(frame%10<4)block(9,14,3,1,cream);
    }
    std::wstring stat(const adv::Profile& profile,unsigned item){
        switch(item){
        case adv::coupe:return L"Handling   Balanced";
        case adv::four_wd:return L"Traction   All terrain";
        case adv::f_type:return L"Speed   Fastest car";
        case adv::comet:return L"Agile   +12% turn";
        case adv::boost_kit:return L"Current car   +25% boost";
        case adv::endurance:{
            auto n=profile.tank;
            return profile.owns(item)?L"180 s   Max tank":std::to_wstring(adv::flight_seconds[n])+L" s  >  "+
                std::to_wstring(adv::flight_seconds[n+1])+L" s";
        }
        default:return L"Top speed   "+std::to_wstring(adv::offers[item].speed)+L" km/h";
        }
    }
    void showroom(const adv::Vendor& shop,const adv::Profile& profile,unsigned item,int frame){
        const auto color=accent(shop.type);
        const auto& offer=adv::offers[item];
        const bool owned=profile.owns(item);
        if(bitmap.scale>1)bitmap.panel(15,34,226,156,7,ink);
        else {bar(15,34,226,156,ink);bar(18,32,220,3,color);}
        glyph(shop.type,24,43,1,color);
        bitmap.text(island_text(shop.name),{38,39,156,55},DT_SINGLELINE,cream);
        small(std::to_wstring(profile.credits)+L" Trax Bux",150,41,232,color,DT_RIGHT);
        portrait(shop.type,frame);
        constexpr const wchar_t* dealers[]{L"MAX",L"CAPTAIN JO",L"SKYE"};
        bar(24,132,69,14,color);
        small(dealers[unsigned(shop.type)],24,134,93,ink,DT_CENTER);
        if(bitmap.scale>1){
            bitmap.panel(100,60,132,25,5,slate);
            bitmap.heading(island_text(offer.name),{110,60,222,85},RGB(243,248,251),12,DT_CENTER);
        }else {bar(100,60,132,25,slate);centered(island_text(offer.name),109,65,114,cream);}
        for(int i=0;i<4;++i){
            bar(104+i,72-i,1,2*i+1,color);
            bar(227-i,72-i,1,2*i+1,color);
        }
        centered(stat(profile,item),98,88,136,mint);
        std::wstring detail;
        if(item==adv::tern)detail=std::to_wstring(adv::flight_seconds[profile.tank])+L" s per flight";
        else if(item==adv::helicopter)detail=L"Helicopter  /  Rescue jobs";
        else if(item==adv::solar_tern)detail=L"Unlimited flight";
        else if(item==adv::endurance)detail=L"Tern-7 flight time";
        else if(offer.dealer==adv::Dealer::docks)detail=item==adv::skimmer?L"Sit-down watercraft":L"Stand-up watercraft";
        else detail=item==adv::boost_kit?L"Garage upgrade":L"Road vehicle";
        small(detail,100,105,232,muted,DT_CENTER);
        centered(owned?L"Owned":std::to_wstring(offer.price)+L" Trax Bux",100,125,132,gold);
        std::wstring action;
        if(profile.level()<offer.level)action=L"Unlocks at level "+std::to_wstring(offer.level);
        else if(!profile.available(item))action=L"Buy a Tern-7 first";
        else if(owned && item==adv::boost_kit)action=L"Visit Works for more";
        else if(owned && item==adv::endurance)action=L"Fully upgraded";
        else if(owned)action=L"Enter / A   Drive";
        else if(profile.credits<offer.price)action=L"Need "+std::to_wstring(offer.price-profile.credits)+L" more Bux";
        else action=L"Enter / A   Buy";
        bar(24,152,208,1,slate);
        centered(action,20,155,216,color);
        small(L"Left / Right   Browse             Esc / X   Back",20,174,236,cream,DT_CENTER);
    }
    void workshop(const adv::Vendor& shop,const adv::Profile& profile,unsigned selected,bool installed){
        const auto coral=accent(shop.type);
        if(bitmap.scale>1)bitmap.panel(16,20,224,184,7,ink);
        else {bar(16,20,224,184,ink);bar(16,20,224,3,coral);}
        glyph(shop.type,25,32,1,coral);
        bitmap.text(island_text(shop.name),{39,28,155,44},DT_SINGLELINE,cream);
        small(std::to_wstring(profile.credits)+L" Bux",150,31,230,gold,DT_RIGHT);
        small(L"WORKS   /   "+island_text(adv::offers[profile.selected].name),25,47,231,mint);
        for(unsigned i=0;i<adv::upgrade_count;++i){
            const auto& line=adv::upgrades[i];
            const auto tier=profile.tier(adv::Upgrade(i));
            const int y=63+19*i;
            if(i==selected){
                if(bitmap.scale>1)bitmap.panel(23,y,210,17,4,slate);
                else {bar(23,y,210,17,slate);bar(23,y,3,17,coral);}
            }
            bitmap.text(line.name,{30,y+1,135,y+17},DT_SINGLELINE,i==selected?gold:cream);
            for(unsigned j=0;j<3;++j)bar(139+j*12,y+6,10,6,j<tier?mint:RGB(66,93,103));
            small(tier==3?L"MAX":std::to_wstring(line.cost[tier])+L" Bux",174,y+4,228,cream,DT_RIGHT);
        }
        const auto& line=adv::upgrades[selected];
        const unsigned tier=profile.tier(adv::Upgrade(selected));
        const auto gain=[&](unsigned n){return L"+"+std::to_wstring(line.percent[n])+L"%";};
        constexpr const wchar_t* stats[]{L"Boost time",L"Boost thrust",L"Steering lock",L"Drive power"};
        centered(std::wstring(stats[selected])+L"   "+gain(tier)+(tier<3?L"  >  "+gain(tier+1):L""),24,143,208,mint);
        const auto prompt=installed?L"Upgrade fitted!":tier==3?L"Fully upgraded":
            profile.credits<line.cost[tier]?L"Need "+std::to_wstring(line.cost[tier]-profile.credits)+L" more Bux":
            L"Enter / A   Buy tier "+std::to_wstring(tier+1);
        centered(prompt,20,161,216,gold);
        small(L"Up / Down   Choose       Esc / B   Back",20,186,236,cream,DT_CENTER);
    }
    static constexpr std::array<unsigned,8> rides{adv::coupe,adv::four_wd,adv::f_type,adv::skimmer,adv::switchback,adv::tern,adv::solar_tern,adv::helicopter};
    void wheel(const adv::Profile& profile,const adv::Drive& drive,unsigned item,std::span<const unsigned> rides){
        if(bitmap.scale>1)bitmap.panel(21,8,214,208,7,ink);
        else {bar(21,8,214,208,ink);bar(24,8,208,2,mint);}
        centered(L"VEHICLE WHEEL",24,12,208,cream);
        const double step=6.28318530718/rides.size();
        for(unsigned i=0;i<rides.size();++i){
            const auto id=rides[i];
            const auto& model=adv::offers[id];
            const auto color=accent(model.dealer);
            const auto at=[&](double angle,double radius){
                return POINT{LONG(std::round(128+std::sin(angle)*radius)),LONG(std::round(107-std::cos(angle)*radius))};
            };
            POINT sector[16];
            for(int j=0;j<8;++j){
                const auto angle=step*(i+(j/7.-.5)*.96);
                sector[j]=at(angle,77);sector[15-j]=at(angle,41);
            }
            SelectObject(bitmap.dc,GetStockObject(DC_BRUSH));SetDCBrushColor(bitmap.dc,item==id?color:slate);
            SelectObject(bitmap.dc,GetStockObject(DC_PEN));SetDCPenColor(bitmap.dc,ink);
            Polygon(bitmap.dc,sector,16);
            const auto q=at(i*step,59);
            if(rides.size()<=10)glyph(model.dealer,q.x-9,q.y-10,2,item==id?ink:profile.owns(id)?color:muted);
            constexpr const wchar_t* tags[]{L"Coupe",L"4WD",L"F-Type",L"Skim",L"Switch",L"Tern-7",L"Solar",L"Heli",L"GT",L"Buggy",L"RS",L"Comet",L"Scout",L"Dusk"};
            small(tags[id>=adv::classic_gt?8+id-adv::classic_gt:i],q.x-19,q.y+(rides.size()>10?-3:5),q.x+19,item==id?ink:cream,DT_CENTER);
            if(!profile.owns(id)){
                const auto lock=rides.size()>10?at(i*step,75):POINT{q.x+9,q.y-10};
                bar(lock.x-3,lock.y-2,6,5,ink);bar(lock.x-2,lock.y-4,4,4,cream);bar(lock.x-3,lock.y-2,6,4,muted);
            }
        }
        const auto& offer=adv::offers[item];
        centered(island_text(offer.name),88,91,80,accent(offer.dealer));
        std::wstring detail=offer.dealer==adv::Dealer::motors?L"Road":offer.dealer==adv::Dealer::docks?L"Water":item==adv::helicopter?L"Rescue jobs":item==adv::solar_tern?
            L"Unlimited":std::to_wstring(adv::flight_seconds[profile.tank])+L" s flight";
        small(detail,88,110,168,cream,DT_CENTER);
        const std::wstring action=!profile.owns(item)?
            (offer.dealer==adv::Dealer::motors?L"Buy at Motors":offer.dealer==adv::Dealer::docks?L"Buy at a dock":L"Buy at Vale Airport"):
            !drive.can_switch(item)?L"Move near water to launch":L"Enter / A   Switch";
        centered(action,23,184,210,gold);
        small(L"Stick or arrows   Select       Esc / X   Back",23,201,233,mint,DT_CENTER);
    }
public:
    std::optional<unsigned> choose(GameHost& host,adv::Profile& profile,adv::Drive& drive,
                                   srf::Gamepad* pad,const adv::Vendor* shop,const std::filesystem::path& path,
                                   const std::function<bool()>& interrupted){
        std::vector<unsigned> items;
        const bool mechanic=shop && shop->type==adv::Dealer::mechanic;
        ULONGLONG fitted_until=0;
        if(mechanic){
            for(unsigned i=0;i<adv::upgrade_count;++i)items.push_back(i);
        }else if(shop){
            for(unsigned i=0;i<adv::classic_gt;++i)if(adv::offers[i].dealer==shop->type)items.push_back(i);
            if(shop->type==adv::Dealer::motors)items.push_back(adv::comet);
        }else{
            items.assign(rides.begin(),rides.end());
            for(auto id:adv::road_cars)if(id>=adv::classic_gt && profile.owns(id))items.push_back(id);
        }
        const auto active=drive.craft()?drive.craft()->item:unsigned(profile.selected);
        const auto pick=std::ranges::find(items,active);
        unsigned index=mechanic || pick==items.end()?0:unsigned(pick-items.begin());
        BootWindowInput keys;
        const auto title=L"Stunt Race FX - Adventure Trax - "+(shop?island_text(shop->name):std::wstring(L"Vehicle wheel"));
        GameScreen screen(host,title.c_str(),boot_window_proc,&keys);
        host.presenter->clear_bonus_overlay();
        auto& layer=host.presenter->pause_panel;
        unsigned previous=0xffff;
        std::optional<unsigned> result;
        while(!game_closing && !keys.quit && !interrupted()){
            unsigned taps=0;
            MSG msg{};
            while(PeekMessageW(&msg,nullptr,0,0,PM_REMOVE)){
                if(msg.message==WM_QUIT)game_closing=true;
                const auto before=keys.held();
                TranslateMessage(&msg);DispatchMessageW(&msg);
                // A short selection tap can begin and end during one render.
                if(msg.hwnd==host.window && msg.message==WM_KEYDOWN && !(msg.lParam&(1L<<30)))
                    taps|=keys.held()&~before;
            }
            const bool focused=game_focused(host.window);
            const unsigned held=keys.held()|(pad?pad->poll_frontend(focused):0);
            const auto edge=focused?((held&~previous)|taps):0;previous=held;
            if(keys.escape || (edge&0x4080) || game_closing)break;
            if(!shop && pad)if(const auto angle=pad->wheel_direction(focused))
                index=unsigned(std::lround((*angle/6.28318530718+1)*items.size()))%unsigned(items.size());
            if(edge&0x0500)index=(index+1)%unsigned(items.size());
            if(edge&0x0a00)index=(index+unsigned(items.size())-1)%unsigned(items.size());
            const auto item=items[index];
            if(mechanic){
                if(edge&0x0f00)fitted_until=0;
                if((edge&0x9000) && profile.upgrade(adv::Upgrade(item))){
                    profile.save(path);drive.apply_upgrades();fitted_until=GetTickCount64()+1100;
                }
            }else if(edge&0x9000){
                const bool ready=profile.owns(item)?drive.can_switch(item):
                    shop && profile.available(item) && profile.credits>=adv::offers[item].price;
                if(ready){result=item;break;}
            }
            bitmap.clear();
            if(mechanic)workshop(*shop,profile,item,GetTickCount64()<fitted_until);
            else if(shop)showroom(*shop,profile,item,int((GetTickCount64()/90)%380));
            else wheel(profile,drive,item,items);
            bitmap.overlay(layer);
            host.presenter->render();
            Sleep(12);
        }
        layer.clear();pause_arrow=0;gps_tick=~0u;
        SetWindowTextW(host.window,L"Stunt Race FX - Adventure Trax - Stunt Island");
        return result;
    }
