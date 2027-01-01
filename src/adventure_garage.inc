// Garage mode uses the very same houses, cars and road faces as free drive.
bool leave_home(GameHost& host,const srf::Rom& rom,adv::Session& session,adv::Drive& drive,
                IslandCourseView& view,IslandScenery& scenery,BootWindowInput& keys,srf::Gamepad* pad,
                const std::filesystem::path& path,unsigned house,const std::function<bool()>& interrupted={}){
    auto& profile=session.profile;
    const auto& home=adv::homes.at(house);
    auto& renderer=*host.presenter;
    const double forward=home.facing()>0?0.:std::numbers::pi;
    const double exit_yaw=house?forward:adv::garage_heading*6.28318530718/65536.;
    std::vector<unsigned> cars;
    for(auto i:adv::road_cars)if(profile.owns(i))cars.push_back(i);
    unsigned index=unsigned(std::ranges::find(cars,unsigned(profile.selected))-cars.begin());
    unsigned held_before=0xffff,row=0;
    bool customizing=false;
    adv::Trim draft;
    const auto select=[&](int direction){
        const auto cycle=[&](unsigned& value,const auto& options){
            value=(value+unsigned(options.size())+direction)%unsigned(options.size());
        };
        switch(row){
        case 0:cycle(draft.build,adv::builds);break;
        case 1:cycle(draft.paint,adv::paints);break;
        case 2:cycle(draft.livery,adv::liveries);break;
        case 3:cycle(draft.wheels,adv::rims);break;
        }
    };
    SetWindowTextW(host.window,L"Stunt Race FX - Adventure Trax - Home garage");
    keys.reset_keyboard();
    ResultBitmap card(renderer.modern_ui());
    const auto bar=[&](int x,int y,int w,int h,COLORREF color){
        RECT r{x,y,x+w,y+h};SetDCBrushColor(card.dc,color);
        FillRect(card.dc,&r,static_cast<HBRUSH>(GetStockObject(DC_BRUSH)));
    };
    const auto draw_card=[&]{
        constexpr COLORREF ink=RGB(15,33,43),mint=RGB(112,211,182),cream=RGB(250,238,202),gold=RGB(255,188,83);
        constexpr UINT left=DT_LEFT|DT_SINGLELINE,right=DT_RIGHT|DT_SINGLELINE,center=DT_CENTER|DT_SINGLELINE;
        card.clear();
        const auto panel=[&](int x,int y,int w,int h,COLORREF color){
            if(card.scale>1)card.panel(x,y,w,h,4,color);
            else bar(x,y,w,h,color);
        };
        const auto id=cars[index];
        const auto& setup=profile.cars[id];
        const auto& trim=customizing?draft:setup.trim;
        panel(10,9,236,21,ink);
        card.text(island_text(home.name),{17,12,144,28},left,cream);
        card.compact_text(L"Lv "+std::to_wstring(profile.level())+L"   "+std::to_wstring(profile.credits)+L" Bux",{137,15,239,28},right,mint);
        if(customizing){
            panel(10,141,236,73,ink);
            constexpr const wchar_t* labels[]{L"Build",L"Paint",L"Livery",L"Wheels"};
            const wchar_t* values[]{adv::builds[trim.build],adv::paints[trim.paint],adv::liveries[trim.livery],adv::rims[trim.wheels]};
            for(unsigned k=0;k<4;++k){
                const int x=14+(k%2)*115,y=145+(k/2)*17;
                if(row==k)panel(x,y,112,16,mint);
                card.compact_text(labels[k],{x+4,y+4,x+50,y+16},left,row==k?ink:cream);
                card.compact_text(values[k],{x+45,y+4,x+108,y+16},right,row==k?ink:gold);
            }
            constexpr const wchar_t* handling[]{L"Factory handling",L"Extra drive power",L"Sharper turns and softer landings",
                L"Tighter turns and more drift boost",L"Rough ground grip and soft landings"};
            card.compact_text(handling[trim.build],{12,183,244,197},center,cream);
            card.compact_text(L"Up/Down Pick   L/R Edit   Enter/A Save   Esc/X Back",{10,199,246,212},center,mint);
        }else{
            for(auto& barn:adv::barns)if(!profile.owns(barn.car)){
                panel(36,33,184,15,ink);
                card.compact_text(std::wstring(L"Barn   ")+barn.clue,{37,36,219,48},center,gold);
                break;
            }
            panel(16,157,224,57,ink);
            card.compact_text(L"CAR  "+std::to_wstring(index+1)+L"/"+std::to_wstring(cars.size()),{23,164,76,178},left,mint);
            const auto title=island_text(adv::offers[id].name);
            if(card.scale>1)card.heading(title,{76,159,180,181},gold,12,DT_CENTER);
            else card.text(title,{76,162,180,180},center,gold);
            card.compact_text(adv::builds[trim.build],{176,164,232,178},right,cream);
            for(unsigned k=0;k<adv::upgrade_count;++k){
                constexpr const wchar_t* tags[]{L"Time",L"Boost",L"Tires",L"Power"};
                const int x=24+53*k;
                card.compact_text(tags[k],{x,181,x+29,193},left,cream);
                for(unsigned j=0;j<3;++j)bar(x+29+6*j,183,5,6,j<std::max(profile.tiers[k],setup.levels[k])?mint:RGB(54,85,98));
            }
            card.compact_text(L"L/R  Car    Up  Customize    Enter / A  Drive",{17,199,239,212},center,mint);
        }
        card.overlay(renderer.pause_panel);
    };
    draw_card();
    const auto actors=scenery.actors(session,drive.bridge_position(),0,&drive);
    bool rolling=false;
    double elapsed=0.;
    auto last=std::chrono::steady_clock::now();
    const auto ease=[](double t){t=std::clamp(t,0.,1.);return t*t*(3.-2.*t);};
    while(!game_closing && !keys.quit){
        unsigned taps=0;
        MSG msg{};
        while(PeekMessageW(&msg,nullptr,0,0,PM_REMOVE)){
            if(msg.message==WM_QUIT)game_closing=true;
            const auto before=keys.held();
            TranslateMessage(&msg);DispatchMessageW(&msg);
            if(msg.hwnd==host.window && msg.message==WM_KEYDOWN && !(msg.lParam&(1L<<30)))
                taps|=keys.held()&~before;
        }
        const auto now=std::chrono::steady_clock::now();
        const double dt=std::min(.15,std::chrono::duration<double>(now-last).count());last=now;
        const bool focused=game_focused(host.window);
        const unsigned held=keys.held()|(pad?pad->poll_frontend(focused):0);
        const unsigned edge=focused?((held&~held_before)|taps):0;held_before=held;
        if(interrupted && interrupted()){renderer.pause_panel.clear();return false;}
        if(!focused && !game_xr){Sleep(16);continue;}
        const bool back=keys.escape || (edge&0x4080);
        if(customizing){
            if(back || (edge&0x9000)){
                if(!back){
                    profile.cars[cars[index]].trim=draft;
                    profile.save(path);
                    drive.apply_upgrades();
                }
                customizing=false;keys.escape=false;
            }else if(edge&0x0c00)row=(row+((edge&0x0400)?1:3))%4;
            else if(edge&0x0300)select((edge&0x0100)?1:-1);
            if(edge || back)draw_card();
        }else if(!rolling){
            if(back){renderer.pause_panel.clear();return false;}
            if(edge&0x0300){
                index=(index+((edge&0x0100)?1:unsigned(cars.size()-1)))%unsigned(cars.size());
                draw_card();
            }else if(edge&0x0c00){
                customizing=true;draft=profile.cars[cars[index]].trim;row=0;
                draw_card();
            }else if(edge&0x9000){
                rolling=true;renderer.pause_panel.clear();
                SetWindowTextW(host.window,L"Stunt Race FX - Adventure Trax - Leaving garage");
            }
        }else{
            if(focused)elapsed+=dt;
            if(elapsed>=2.8 || (elapsed>.35 && (edge&0x9000)))break;
        }
        const double t=ease(elapsed/2.8),turn=ease((elapsed-1.5)/1.3);
        const double travel=(std::abs(home.approach)-435.)*t;
        const auto p=home.at(0,customizing?980.:435.+travel);
        const double yaw=customizing?forward-.66:std::lerp(forward,exit_yaw,turn);
        const double ground=session.island.surface(p,session.island.land_height(p)-80,1,false).y;
        auto vehicle=drive.rival(cars[index],{p,ground,std::uint16_t(std::lround(yaw*65536./6.28318530718))});
        const double orbit=ease((elapsed-.56)/2.24);
        const double camera=std::lerp(forward+3.43,exit_yaw,orbit);
        auto pose=vehicle_pose(rom,vehicle,vehicle,true,1.f,std::uint8_t(int(camera*256./6.28318530718)));
        pose.trim=customizing?draft:profile.cars[cars[index]].trim;
        for(auto& sprite:pose.sprites)if(sprite.wheel)sprite.spin=float(-travel/n64::tire_radius(sprite));
        scenery.localize(pose,p);
        // Flank the selected car with the previous and next owned cars.
        // Leave the driveway clear for the exit animation.
        std::array<RenderVehicle,3> display;
        display[0]=std::move(pose);
        display[0].parked=!rolling;
        unsigned count=1;
        if(!customizing && !rolling)for(int side:{1,-1}){
            if(count>=cars.size())break;
            const auto id=cars[(index+cars.size()+side)%cars.size()];
            const auto bay=home.at(side*290.,132.);
            const auto v=drive.rival(id,{bay,session.island.ground(bay),std::uint16_t(home.facing()>0?0:32768)});
            auto& neighbor=display[count++];
            neighbor=vehicle_pose(rom,v,v,false,1.f,std::uint8_t(int(camera*256./6.28318530718)));
            neighbor.trim=profile.cars[id].trim;
            neighbor.parked=true;
            scenery.localize(neighbor,bay);
        }
        auto cars_on_screen=std::span(display).first(count);
        scenery.seat(cars_on_screen);
        view.draw(renderer,cars_on_screen,drive,actors);
        const float wide=float(1.-orbit);
        auto aim=display[0].position;
        const bool tall=adv::chassis(cars[index])==adv::four_wd;
        if(customizing)aim[1]+=tall?133:73;
        else {aim[0]+=float(home.facing())*wide*290;aim[1]-=30+wide*160;}
        const auto target=renderer.normalize_world(aim);
        controls.target_x=target[0];controls.target_y=target[1];controls.target_z=target[2];
        controls.yaw=float(camera);controls.pitch=-.18f-.07f*wide;
        controls.distance=renderer.normalized_distance(customizing?(tall?985:830):900+wide*2190);controls.zoom=2.f;
        renderer.render();
    }
    renderer.pause_panel.clear();
    if(game_closing || keys.quit)return false;
    profile.set_home(house);profile.selected=int(cars[index]);profile.save(path);
    drive.spawn(home.exit,house?home.facing()>0?0:32768:adv::garage_heading);
    keys.reset_keyboard();pause_arrow=0;
    SetWindowTextW(host.window,L"Stunt Race FX - Adventure Trax - Stunt Island");
    return true;
}

bool buy_home(GameHost& host,adv::Profile& profile,unsigned id,const std::filesystem::path& path,
              const std::function<bool()>& interrupted){
    const auto& house=adv::homes[id];
    const bool afford=profile.credits>=house.price;
    const auto cost=std::to_wstring(house.price)+L" Trax Bux";
    std::wstring info=L"Balance   "+std::to_wstring(profile.credits)+L" Trax Bux\r\n\r\n";
    if(!afford)info+=L"Earn "+std::to_wstring(house.price-profile.credits)+L" more Bux to buy this garage.";
    else info+=L"Make this your home and save. Enter the garage again to choose or customize a car.";
    if(!game_result(host,{island_text(house.name),L"Buy this garage for "+cost+L"?",info,afford?L"Buy & save":L"Back",
                         afford?L"Cancel":L""},{},interrupted) || !afford || !profile.set_home(id))return false;
    profile.save(path);
    return true;
}
