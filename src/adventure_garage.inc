// Garage mode uses the very same houses, cars and road faces as free drive.
bool leave_home(GameHost& host,const srf::Rom& rom,adv::Session& session,adv::Drive& drive,
                IslandCourseView& view,IslandScenery& scenery,BootWindowInput& keys,srf::Gamepad* pad,
                const std::filesystem::path& path){
    auto& profile=session.profile;
    const auto& home=adv::homes.at(profile.home);
    auto& renderer=*host.presenter;
    const double forward=home.facing()>0?0.:std::numbers::pi;
    const double exit_yaw=profile.home?forward:adv::garage_heading*6.28318530718/65536.;
    std::vector<unsigned> cars;
    for(unsigned i=0;i<adv::car_names.size();++i)if(profile.owns(i))cars.push_back(i);
    unsigned index=unsigned(std::ranges::find(cars,unsigned(profile.selected))-cars.begin());
    unsigned held_before=0xffff;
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
        if(card.scale>1)card.panel(10,10,236,20,5,ink);
        else {bar(10,10,236,20,ink);bar(10,10,4,20,mint);}
        card.text(island_text(home.name),{19,13,148,29},left,cream);
        card.compact_text(L"Lv "+std::to_wstring(profile.level())+L"    "+std::to_wstring(profile.credits)+L" Trax Bux",
                          {138,16,240,28},right,mint);
        if(card.scale>1){card.panel(21,163,214,50,6,ink);card.panel(28,173,50,15,4,mint);}
        else {bar(21,165,214,48,ink);bar(25,163,206,3,mint);bar(28,173,50,15,mint);}
        card.compact_text(L"CAR   "+std::to_wstring(index+1)+L"/"+std::to_wstring(cars.size()),{29,176,77,188},center,ink);
        if(card.scale>1)card.heading(island_text(adv::car_names[cars[index]]),{91,169,165,191},gold,12,DT_CENTER);
        else card.text(island_text(adv::car_names[cars[index]]),{84,173,172,189},center,gold);
        if(cars.size()>1)for(int i=0;i<5;++i){
            bar(85+i,180-i,1,2*i+1,mint);bar(170-i,180-i,1,2*i+1,mint);
        }
        card.compact_text(std::ranges::any_of(profile.tiers,[](unsigned n){return n>0;})?L"TUNED":L"STOCK",{174,176,228,189},right,cream);
        bar(29,192,198,1,RGB(48,81,91));
        card.compact_text(cars.size()>1?L"Left / Right   Choose":L"Esc / X   Back",{29,198,137,210},left,cream);
        card.text(L"Enter / A  Drive",{124,195,226,211},right,mint);
        card.overlay(renderer.pause_panel);
    };
    draw_card();
    const auto actors=scenery.actors(session,drive.bridge_position(),0,&drive);
    bool rolling=false;
    double elapsed=0.;
    auto last=std::chrono::steady_clock::now();
    const auto ease=[](double t){t=std::clamp(t,0.,1.);return t*t*(3.-2.*t);};
    while(!game_closing && !keys.quit){
        MSG msg{};
        while(PeekMessageW(&msg,nullptr,0,0,PM_REMOVE)){
            if(msg.message==WM_QUIT)game_closing=true;
            TranslateMessage(&msg);DispatchMessageW(&msg);
        }
        const auto now=std::chrono::steady_clock::now();
        const double dt=std::min(.15,std::chrono::duration<double>(now-last).count());last=now;
        const bool focused=game_focused(host.window);
        const unsigned held=keys.held()|(pad?pad->poll_frontend(focused):0);
        const unsigned edge=focused?held&~held_before:0;held_before=held;
        if(!focused && !game_xr){Sleep(16);continue;}
        if(!rolling){
            if(keys.escape || (edge&0x4000)){renderer.pause_panel.clear();return false;}
            if(edge&0x0300){
                index=(index+((edge&0x0100)?1:unsigned(cars.size()-1)))%unsigned(cars.size());
                draw_card();
            }
            if(edge&0x9000){
                profile.selected=int(cars[index]);profile.save(path);
                rolling=true;renderer.pause_panel.clear();
                SetWindowTextW(host.window,L"Stunt Race FX - Adventure Trax - Leaving garage");
            }
        }else{
            if(focused)elapsed+=dt;
            if(elapsed>=2.8 || (elapsed>.35 && (edge&0x9000)))break;
        }
        const double t=ease(elapsed/2.8),turn=ease((elapsed-1.5)/1.3);
        const double travel=(std::abs(home.approach)-300.)*t;
        const auto p=home.at(0,300.+travel);
        const double yaw=std::lerp(forward,exit_yaw,turn);
        const double ground=session.island.surface(p,session.island.land_height(p)-80,1,false).y;
        auto vehicle=drive.rival(cars[index],{p,ground,std::uint16_t(std::lround(yaw*65536./6.28318530718))});
        const double orbit=ease((elapsed-.56)/2.24);
        const double camera=std::lerp(forward+3.43,exit_yaw,orbit);
        auto pose=vehicle_pose(rom,vehicle,vehicle,true,1.f,std::uint8_t(int(camera*256./6.28318530718)));
        for(auto& sprite:pose.sprites)if(sprite.wheel)sprite.spin=float(-travel/n64::tire_radius(sprite));
        scenery.localize(pose,p);
        auto cars_on_screen=std::span(&pose,1);
        scenery.seat(cars_on_screen);
        view.draw(renderer,cars_on_screen,drive,actors);
        const float wide=float(1.-orbit);
        auto aim=pose.position;
        aim[0]+=float(home.facing())*wide*290;aim[1]-=30+wide*160;
        const auto target=renderer.normalize_world(aim);
        controls.target_x=target[0];controls.target_y=target[1];controls.target_z=target[2];
        controls.yaw=float(camera);controls.pitch=-.18f-.07f*wide;
        controls.distance=renderer.normalized_distance(900+wide*2190);controls.zoom=2.f;
        renderer.render();
    }
    renderer.pause_panel.clear();
    if(game_closing || keys.quit)return false;
    drive.spawn(home.exit,profile.home?home.facing()>0?0:32768:adv::garage_heading);
    keys.reset_keyboard();pause_arrow=0;
    SetWindowTextW(host.window,L"Stunt Race FX - Adventure Trax - Stunt Island");
    return true;
}

bool visit_home(GameHost& host,adv::Profile& profile,unsigned id,const std::filesystem::path& path){
    const auto& house=adv::homes[id];
    const bool owned=profile.has_home(id);
    const bool afford=owned || profile.credits>=house.price;
    const auto title=island_text(house.name);
    const auto cost=std::to_wstring(house.price)+L" Trax Bux";
    const auto question=!owned?L"Buy this garage for "+cost+L"?":
        id==profile.home?std::wstring(L"Save your progress here?"):std::wstring(L"Make this your home garage?");
    std::wstring info=L"Balance   "+std::to_wstring(profile.credits)+L" Trax Bux\r\n\r\n";
    if(!afford)info+=L"Earn "+std::to_wstring(house.price-profile.credits)+L" more Bux to buy this garage.";
    else info+=L"Your career will be saved. Next time you play, you will choose your car and drive out from here.";
    if(!game_result(host,{title,question,info,afford?(owned?L"Save here":L"Buy & save"):L"Back",afford?L"Cancel":L""}) || !afford)return false;
    if(!profile.set_home(id))return false;
    profile.save(path);
    return true;
}
