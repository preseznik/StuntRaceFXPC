#include "srf/local_race.hpp"
#include "battle_lobby_art.hpp"
#ifdef SRF_NAVIGATION_TEST
#include <SDL3/SDL_gamepad.h>
#endif

namespace {
#ifdef SRF_NAVIGATION_TEST
class BattleTestPads {
    std::array<SDL_JoystickID,2> ids_{};
    std::array<SDL_Joystick*,2> pads_{};
public:
    BattleTestPads() {
        if(!private_test_desktop() || GetEnvironmentVariableW(L"SRF_TEST_BATTLE_PADS",nullptr,0)==0)return;
        SDL_VirtualJoystickDesc desc{};
        SDL_INIT_INTERFACE(&desc);
        desc.type=SDL_JOYSTICK_TYPE_GAMEPAD;
        desc.nbuttons=SDL_GAMEPAD_BUTTON_COUNT;
        desc.button_mask=(1u<<SDL_GAMEPAD_BUTTON_COUNT)-1;
        desc.name="Battle Trax navigation test";
        for(unsigned i=0;i<ids_.size();++i) {
            ids_[i]=SDL_AttachVirtualJoystick(&desc);
            if(ids_[i])pads_[i]=SDL_OpenJoystick(ids_[i]);
        }
        battle_test_input=[this](unsigned index,unsigned buttons){
            if(index>=pads_.size() || !pads_[index])return;
            SDL_SetJoystickVirtualButton(pads_[index],SDL_GAMEPAD_BUTTON_SOUTH,(buttons&1)!=0);
            SDL_SetJoystickVirtualButton(pads_[index],SDL_GAMEPAD_BUTTON_START,(buttons&2)!=0);
            SDL_SetJoystickVirtualButton(pads_[index],SDL_GAMEPAD_BUTTON_EAST,(buttons&4)!=0);
            SDL_SetJoystickVirtualButton(pads_[index],SDL_GAMEPAD_BUTTON_DPAD_RIGHT,(buttons&8)!=0);
            SDL_SetJoystickVirtualButton(pads_[index],SDL_GAMEPAD_BUTTON_DPAD_LEFT,(buttons&16)!=0);
        };
    }
    ~BattleTestPads() {
        battle_test_input={};
        for(unsigned i=0;i<ids_.size();++i) {
            if(pads_[i])SDL_CloseJoystick(pads_[i]);
            if(ids_[i])SDL_DetachVirtualJoystick(ids_[i]);
        }
    }
};
#endif
enum class BattleKeys { none, wasd, arrows };
struct BattleSeat {
    std::uint32_t device{};
    BattleKeys keyboard{};
    srf::PlayerCar car{};
    bool ready{};
};

std::uint16_t battle_keyboard(const BootWindowInput& keys,BattleKeys keyboard) {
    if(keyboard==BattleKeys::none)return 0;
    constexpr std::array<unsigned,7> wasd{'W','S','A','D',VK_SPACE,'Q','X'};
    constexpr std::array<unsigned,7> arrows{VK_UP,VK_DOWN,VK_LEFT,VK_RIGHT,VK_RETURN,VK_END,VK_DELETE};
    constexpr std::array<std::uint16_t,7> buttons{0x10,0x40,1,2,0x400,srf::drift_button,0x20};
    const auto& scheme=keyboard==BattleKeys::wasd?wasd:arrows;
    std::uint16_t held=0;
    for(unsigned i=0;i<scheme.size();++i)if(keys.key(scheme[i]))held|=buttons[i];
    return held;
}

std::uint16_t local_keyboard(const BootWindowInput& keys,bool second) {
    const auto held=[&](unsigned p1,unsigned p2,unsigned alias){
        return second?keys.key(p2):keys.key(p1) || keys.key(alias);
    };
    std::uint16_t buttons=0;
    if(held('W','I',VK_UP))buttons|=0x10;
    if(held('S','K',VK_DOWN))buttons|=0x40;
    if(held('A','J',VK_LEFT))buttons|=1;
    if(held('D','L',VK_RIGHT))buttons|=2;
    if(held(VK_SPACE,'U',VK_SPACE))buttons|=0x400;
    if(held(VK_SHIFT,'Y',VK_SHIFT))buttons|=srf::drift_button;
    if(held('X','O','X'))buttons|=0x20;
    return buttons;
}

void play_local_race(GameHost& host,const srf::Rom& rom,srf::LocalCourse course,srf::PlayerCar first,
                     srf::PlayerCar second,bool cpu,const std::filesystem::path& controller,
                     srf::DrivingPhysics physics=srf::DrivingPhysics::original,bool direct=false,
                     std::span<const BattleSeat> seats={}) {
    using namespace srf;
    std::array<PlayerCar,max_lan_drivers-2> extra{};
    for(unsigned i=2;i<seats.size();++i)extra[i-2]=seats[i].car;
    LocalRace race(rom,course,first,second,cpu,std::span(extra).first(seats.empty()?0:seats.size()-2),
                   physics,course.index!=practice_course.index);
    const bool battle=race.count()>1;
    const auto regular=supports_lan_course(course.index)?std::optional(static_cast<CourseId>(course.index)):std::nullopt;
    auto world=extract_world(rom,race.scene());
    if(regular && custom_course(*regular))add_custom_models(world,*regular);
    auto road=presentation_surfaces(world,regular,race.bridge_poses());
    std::optional<CourseEnvironment> environment;
    std::optional<CourseScenery> scenery;
    if(regular) {
        environment.emplace(rom,*regular);
        scenery.emplace(rom,*regular);
    }
    const auto bind=[&](Renderer& renderer){
        renderer.select_course(regular);
        if(regular) {
            const auto& colors=generated::course_packages[unsigned(asset_course(*regular))];
            renderer.set_course_colors(colors);
            const auto dusk=*colors.dusk_sprite_sha256?extract_vehicle_sprites(rom,*regular,true):std::vector<WorldSprite>{};
            renderer.load_textures(extract_vehicle_sprites(rom,*regular),dusk);
            renderer.load_backdrop(extract_course_backdrop(rom,*regular));
        }else{
            generated::CoursePackage colors{};
            colors.day_palette=colors.dusk_palette=extract_local_palette(rom,course.index);
            renderer.set_course_colors(colors);renderer.load_textures(extract_local_sprites(rom,course.index));
            renderer.load_backdrop(extract_local_backdrop(rom,course.index));renderer.set_environment({});
        }
        renderer.load_world(world,0);
    };
    controls.race=controls.world=true;
    bind(*host.presenter);
    PauseMenu pause_menu(host);
    BootWindowInput keys;
    const std::wstring title=L"Stunt Race FX — "+std::wstring(course.name)+L" — ";
    GameScreen screen(host,(title+L"Grid").c_str(),stunt_window_proc,&keys);
    std::array<std::unique_ptr<Gamepad>,max_lan_drivers> pads;
    for(unsigned i=0;i<race.count();++i){
        if(seats.empty()?i!=0:seats[i].device==0)continue;
        try{pads[i]=std::make_unique<Gamepad>(controller,std::nullopt,seats.empty()?0:seats[i].device);}
        catch(const std::exception& e){std::cerr<<"Local race controller: "<<e.what()<<'\n';}
    }
    std::vector<BonusDashboard> dashboards;
    dashboards.reserve(race.count());
    for(unsigned i=0;i<race.count();++i)
        dashboards.emplace_back(rom,seats.empty()?(i?second:first):seats[i].car);
    BonusHudBoost boost(rom,0);
    RaceHudText notices(rom);
    CourseHudMap map=regular?CourseHudMap(rom,*regular):CourseHudMap(rom,course.index);
    const auto signal=extract_start_light_tiles(rom),clock_tiles=extract_bonus_hud_tiles(rom);
    const auto palette=bonus_hud_palette(rom,0xf8960);
    std::vector<std::uint32_t> overlay(208*128);
    std::unique_ptr<AudioDevice> audio;
    try{audio=std::make_unique<AudioDevice>(regular?extract_course_audio(rom,*regular):extract_local_audio(rom,course.index));audio->play_music();}
    catch(const std::exception& e){std::cerr<<"Local race audio: "<<e.what()<<'\n';}
    const auto tune=extract_race_audio_tuning(rom.bytes(),race.car(0).body.word(0x66));
    RaceAudioState motor{};
    using Clock=std::chrono::steady_clock;
    auto last=Clock::now();
    double remainder=0;
    unsigned countdown=42;
    bool paused=false,was_paused=false,last_r=false,last_p=false,last_h=false;
    std::wstring caption;
    std::optional<DriftTrails> drift_trails;
    if(physics==DrivingPhysics::enhanced)drift_trails.emplace(world,regular,race.bridge_poses());
    WetTireSpray spray;
    std::array<Vehicle,max_lan_drivers> previous{};
    std::array<DriftInput,max_lan_drivers> drifts{};
    const auto reset=[&]{
        spray.begin_phase(0);
        if(drift_trails)drift_trails->reset();
        if(environment)environment->reset();
        if(scenery)scenery->reset();
        race.reset();countdown=42;remainder=0;paused=false;motor={};
        for(unsigned i=0;i<race.count();++i)previous[i]=race.car(i);
        keys.suppress_held();last=Clock::now();
        if(audio){audio->restart();audio->play_music();}
    };
    reset();
    while(!game_closing){
        MSG msg{};
        while(PeekMessageW(&msg,nullptr,0,0,PM_REMOVE)){
            if(msg.message==WM_QUIT){game_closing=true;return;}
            TranslateMessage(&msg);DispatchMessageW(&msg);
        }
        if(game_closing || keys.quit || keys.escape)return;
        const bool focused=game_focused(host.window);
        std::array<GamepadInput,max_lan_drivers> input{};
        for(unsigned i=0;i<race.count();++i)
            input[i]=combine_player_input(seats.empty()?local_keyboard(keys,i!=0):battle_keyboard(keys,seats[i].keyboard),
                                          pads[i]?pads[i]->poll(focused,!i && race_camera.look):GamepadInput{});
        cycle_race_camera(input[0].cycle_camera);
        const bool restart=std::ranges::any_of(input,&GamepadInput::restart);
        if(paused && restart)return;
        if((keys.key('R') && !last_r) || restart)reset();
        if((keys.key('P') && !last_p) || std::ranges::any_of(input,&GamepadInput::pause))paused=!paused;
        if(std::ranges::any_of(input,&GamepadInput::disconnected))paused=true;
        if(pause_menu.update(paused,focused,pads.front().get()))bind(*host.presenter);
        auto& renderer=*host.presenter;
        const bool wet=renderer.rain_spray_enabled();
        if(keys.key('H') && !last_h)race_hud_visible=!race_hud_visible;
        last_h=keys.key('H');last_r=keys.key('R');last_p=keys.key('P');
        const auto now=Clock::now();
        const auto elapsed=std::min(.20,std::chrono::duration<double>(now-last).count());last=now;
        const bool hold=!focused || paused;
        for(unsigned i=0;i<race.count();++i)drifts[i].sample(input[i].requested,!hold && !countdown);
        if(audio && was_paused!=hold)audio->pause(hold);
        was_paused=hold;
        if(!hold){
            remainder+=elapsed*14;
            if(race_camera.look)race_camera.rotate(float(input[0].look_x*elapsed*2.3),float(input[0].look_y*elapsed*1.7));
            if(input[0].recenter || controls.recenter){race_camera.center();if(!game_xr)controls.recenter=false;}
        }
        while(remainder>=1 && !race.result()){
            --remainder;
            if(countdown){
                for(unsigned i=0;i<race.count();++i)race.note_input(i,input[i].requested);
                --countdown;continue;
            }
            for(unsigned i=0;i<race.count();++i)previous[i]=race.car(i);
            if(environment) {
                const auto phase=race.phase();
                const auto& lead=previous[0].body;
                environment->advance_video((phase+1)*60/14-phase*60/14);
                environment->step(lead,lead.word(0x7a),(phase+1)*100/14);
                scenery->step(lead,lead.word(0x7a),std::span(previous).subspan(1,race.count()-1));
            }
            std::array<std::uint16_t,max_lan_drivers> buttons{};
            std::array<std::optional<std::int16_t>,max_lan_drivers> steering{};
            for(unsigned i=0;i<race.count();++i){
                buttons[i]=drifts[i].consume(input[i].requested);
                steering[i]=input[i].steering_q15;
            }
            race.step(buttons,steering);
            if(drift_trails) {
                drift_trails->begin_phase(race.phase());
                for(unsigned i=0;i<race.count();++i)drift_trails->emit(race.phase(),i,previous[i],race.car(i));
            }
            if(wet) {
                spray.begin_phase(race.phase());
                for(unsigned i=0;i<race.count();++i)spray.emit(race.phase(),i,previous[i],race.car(i));
            }
            if(audio){
                const bool throttle=(input[0].requested&0x10)!=0;
                const auto cues=update_race_audio(motor,tune,race.car(0),{false,throttle});
                audio->update(cues,throttle,(input[0].requested&0x400)!=0,true,true);
            }
        }
        if(race.result()){
            if(audio)audio->pause(true);
            const auto winner=*race.result();
            const std::wstring text=!battle?(winner==0?L"Three laps complete":L"Practice ended"):
                winner==race.count()?L"Draw":cpu && winner==1?L"CPU wins":L"Player "+std::to_wstring(winner+1)+L" wins";
            if(!game_result(host,{L"Results",std::wstring(course.name),text,L"Retry",direct?L"Exit":L"Course selection"}))return;
            reset();continue;
        }
        if(!focused && !game_xr){Sleep(12);continue;}
        const auto state=paused?L"Paused":countdown?L"Grid":L"Driving";
        if(caption!=state){caption=state;SetWindowTextW(host.window,(title+caption).c_str());}
        std::array<RenderVehicle,max_lan_drivers> poses;
        std::array<float,max_lan_drivers> yaw{};
        RECT rect{};GetClientRect(host.window,&rect);
        if(!rect.right || !rect.bottom){Sleep(12);continue;}
        const float blend=paused?1.f:float(remainder);
        for(unsigned i=0;i<race.count();++i){
            const auto& body=race.car(i).body;
            yaw[i]=lerp_angle(previous[i].body.word(0x24),body.word(0x24),blend);
            const auto facing=std::uint8_t(race.car(i).body.word(0x24)>>8);
            poses[i]=vehicle_pose(rom,previous[i],race.car(i),!(i && cpu),blend,facing,!game_xr || !race_camera.mounted());
        }
        auto surface=road.sample(race.bridge_poses());
        road.seat_vehicles(std::span(poses).first(race.count()),surface);
        const auto camera_course=regular.value_or(CourseId::easy_ride);
        const auto camera_surface=regular?road.camera_surface(camera_course):std::span<const RoadTriangle>{};
        const auto ranks=race.standings();
        const auto camera=[&](unsigned i){
            if(game_xr)headset_race_camera(renderer,poses[i],yaw[i],camera_surface,camera_course);
            else chase_camera(renderer,poses[i],yaw[i],camera_surface,camera_course);
            if(!race_hud_visible && !countdown && !paused){renderer.clear_bonus_overlay();return;}
            std::fill(overlay.begin(),overlay.end(),0);
            std::span<const std::uint32_t> panel;
            if(race_hud_visible){
                const auto& body=race.car(i).body;
                const auto lap="LAP "+std::to_string(1+body.word(0x7a))+"/3";
                notices.draw(overlay,seats.empty()?lap:"P"+std::to_string(i+1)+" "+lap,48);
                map.draw_route(overlay,5);
                for(unsigned j=0;j<race.count();++j)map.draw_marker(overlay,race.car(j),j==i?1:6);
                boost.draw_at(overlay,0,body);
                draw_race_stopwatch(overlay,148,race.phase()*100/14,clock_tiles,palette);
                panel=dashboards[i].draw(static_cast<std::int16_t>(body.word(0x4a)),body.word(0x82),0,ranks[i]);
            }
            if(countdown)draw_start_signal(overlay,72,1+(42-countdown)/14,signal,palette);
            renderer.set_bonus_overlay(overlay,15,1,40,panel,0,224,countdown!=0);
        };
        camera(0);
        const float phase=float(race.phase())+blend-1;
        const auto active_poses=std::span(poses).first(race.count());
        if(environment) {
            renderer.set_environment(environment->presentation());
            renderer.set_race_phase(float(race.phase())+blend);
            const auto particles=race.ice()?race.ice()->sprites():race.spray_sprites();
            const unsigned light_frame=countdown?1+(42-countdown)/14:
                camera_course==CourseId::lunar_outpost && race.phase()<14?4:0;
            renderer.load_world(world,0,active_poses,&rom,scenery->poses(),race.snowballs(),race.prop_poses(),
                                race.bridge_poses(),scenery->sprites(),nullptr,{},particles,race.bonus_poses(),light_frame);
        }else renderer.load_world(world,0,active_poses,&rom);
        if(battle)renderer.render({},[&](unsigned i){
            camera(i);
            if(wet)renderer.load_spray(spray,phase);
            if(drift_trails)renderer.load_drift(*drift_trails,phase);
        },{},race.count());
        else {
            if(wet)renderer.load_spray(spray,phase);
            if(drift_trails)renderer.load_drift(*drift_trails,phase);
            renderer.render();
        }
    }
}

void battle_lobby(GameHost& host,const srf::Rom& rom,srf::PlayerCar first,
                  const std::filesystem::path& controller,const srf::Gamepad* menu_pad,bool custom_content) {
    using namespace srf;
    using Clock=std::chrono::steady_clock;
    constexpr auto join_window=std::chrono::seconds(20);
    constexpr std::array keyboard{BattleKeys::wasd,BattleKeys::arrows};
    constexpr std::array join_keys{unsigned('W'),unsigned(VK_UP)};
    constexpr std::array leave_keys{unsigned('Q'),unsigned(VK_END)};
    constexpr std::array car_keys{unsigned('S'),unsigned(VK_DOWN)};
    std::vector<LocalCourse> tracks(battle_courses.begin(),battle_courses.end());
    const auto circuits=std::span(lan_courses).first(custom_content?lan_courses.size():courses.size());
    tracks.insert(tracks.end(),circuits.begin(),circuits.end());
    constexpr std::array cars{PlayerCar::coupe,PlayerCar::four_wd,PlayerCar::f_type,PlayerCar::rally_truck};
    constexpr std::array<std::string_view,7> car_labels{"COUPE","4WD","F-TYPE","KESTREL","CARGO","ROVER","RALLY TRUCK"};
    const auto choices=std::span(cars).first(custom_content?cars.size():cars.size()-1);
    struct LobbyPad {
        std::unique_ptr<Gamepad> pad;
        std::uint16_t held{};
    };
    unsigned course=0;
    PlayerCar cpu_car=PlayerCar::coupe;
    const auto cycle_car=[&](PlayerCar& car,int direction) {
        const auto current=std::ranges::find(choices,car);
        const int index=current==choices.end()?0:int(current-choices.begin())+direction+int(choices.size());
        car=choices[unsigned(index)%choices.size()];
    };
    BattleLobbyArt art;
#ifdef SRF_NAVIGATION_TEST
    BattleTestPads test_pads;
#endif
    while(!game_closing) {
        BootWindowInput keys;
        GameScreen screen(host,L"Stunt Race FX — Battle Trax",boot_window_proc,&keys);
        std::map<std::uint32_t,LobbyPad> pads;
        std::vector<BattleSeat> seats;
        Clock::duration remaining=join_window;
        auto last_frame=Clock::now();
        bool confirmed=false,ticking=false;
        std::array<bool,256> previous{};
        const auto owns_track=[&](std::uint32_t device,BattleKeys scheme) {
            return seats.empty() || (seats.front().device==device && seats.front().keyboard==scheme);
        };
        const auto unlock=[&] {
            confirmed=false;
            if(!seats.empty())seats.front().ready=false;
        };
        const auto confirm=[&](std::uint32_t device,BattleKeys scheme) {
            const auto seat=std::ranges::find_if(seats,[&](const BattleSeat& seat){
                return seat.device==device && seat.keyboard==scheme;
            });
            if(seat!=seats.end()){
                if(seat==seats.begin() && !confirmed)confirmed=true;
                else if(confirmed)seat->ready=!seat->ready;
                return;
            }
            if(seats.size()>=max_lan_drivers)return;
            seats.push_back({device,scheme,seats.empty()?first:cars[(seats.size()-1)%(cars.size()-1)]});
        };
        const auto leave=[&](std::uint32_t device,BattleKeys scheme) {
            if(owns_track(device,scheme))unlock();
            std::erase_if(seats,[&](const BattleSeat& seat){return seat.device==device && seat.keyboard==scheme;});
            if(seats.size()<2)remaining=join_window;
        };
        const auto back=[&](std::uint32_t device,BattleKeys scheme) {
            if(confirmed && owns_track(device,scheme))unlock();
            else leave(device,scheme);
        };
        std::wstring caption;
        const auto show_course=[&] {
            const auto title=L"Stunt Race FX — "+std::wstring(confirmed?L"Track confirmed — ":L"Track selection — ")+
                std::wstring(tracks[course].name)+L" — Battle Trax";
            if(title!=caption){caption=title;SetWindowTextW(host.window,caption.c_str());}
        };
        show_course();
        bool solo=false;
        while(!game_closing && !keys.quit) {
            MSG msg{};
            while(PeekMessageW(&msg,nullptr,0,0,PM_REMOVE)){
                if(msg.message==WM_QUIT){game_closing=true;return;}
                TranslateMessage(&msg);DispatchMessageW(&msg);
            }
            if(game_closing || keys.quit)return;
            const auto now=Clock::now();
            if(ticking)remaining=std::max(Clock::duration::zero(),remaining-(now-last_frame));
            last_frame=now;
            if(keys.escape){
                if(!confirmed)return;
                unlock();
                keys.suppress_held();
            }
            const bool focused=game_focused(host.window);
            const auto edge=[&](unsigned key){return focused && keys.key(key) && !previous[key];};
            constexpr std::array left_keys{unsigned('A'),unsigned(VK_LEFT)},right_keys{unsigned('D'),unsigned(VK_RIGHT)};
            bool left=false,right=false;
            solo=seats.empty() && edge(VK_TAB);
            if(confirmed && seats.front().keyboard!=BattleKeys::none && edge(VK_BACK))unlock();
            for(unsigned i=0;i<keyboard.size();++i) {
                if(edge(join_keys[i]))confirm(0,keyboard[i]);
                if(edge(leave_keys[i]))back(0,keyboard[i]);
                if(owns_track(0,keyboard[i])) {
                    left|=edge(left_keys[i]);
                    right|=edge(right_keys[i]);
                }
                if(edge(car_keys[i])) {
                    auto seat=std::ranges::find(seats,keyboard[i],&BattleSeat::keyboard);
                    if(seat!=seats.end()){cycle_car(seat->car,1);seat->ready=false;}
                    else if(seats.empty())cycle_car(cpu_car,1);
                }
            }
            for(unsigned key=0;key<previous.size();++key)previous[key]=focused && keys.key(key);
            if(menu_pad) {
                const auto devices=menu_pad->connected_devices();
                for(auto it=pads.begin();it!=pads.end();) {
                    if(std::ranges::find(devices,it->first)!=devices.end()){++it;continue;}
                    leave(it->first,BattleKeys::none);
                    it=pads.erase(it);
                }
                for(const auto device:devices) {
                    auto [it,inserted]=pads.try_emplace(device);
                    auto& pad=it->second;
                    if(inserted) {
                        try{pad.pad=std::make_unique<Gamepad>(std::filesystem::path{},std::nullopt,device);}
                        catch(const std::exception& e){std::cerr<<"Battle lobby controller: "<<e.what()<<'\n';}
                    }
                    if(!pad.pad)continue;
                    const auto held=pad.pad->poll_frontend(focused);
                    const auto pressed=held&~pad.held;
                    pad.held=held;
                    const auto seat=std::ranges::find(seats,device,&BattleSeat::device);
                    const bool joined=seat!=seats.end();
                    const int car_direction=int(bool(pressed&0x0400))-int(bool(pressed&0x0800));
                    if(car_direction) {
                        if(joined){cycle_car(seat->car,car_direction);seat->ready=false;}
                        else if(seats.empty())cycle_car(cpu_car,car_direction);
                    }
                    if(pressed&0x0080) {
                        if(seats.empty())return;
                        if(joined)back(device,BattleKeys::none);
                    }else if(pressed&0x9000)confirm(device,BattleKeys::none);
                    if(seats.empty() && (pressed&0x4000))solo=true;
                    if(owns_track(device,BattleKeys::none)) {
                        left|=(pressed&0x0200)!=0;
                        right|=(pressed&0x0100)!=0;
                    }
                }
            }
            if(!confirmed && left!=right)course=(course+(right?1:tracks.size()-1))%tracks.size();
            show_course();
            ticking=focused && confirmed && seats.size()>=2;
            const bool start=ticking && (remaining==Clock::duration::zero() || std::ranges::all_of(seats,&BattleSeat::ready));
            if(focused && ((solo && seats.empty()) || start))break;
            std::array<BattleLobbyArt::Slot,max_lan_drivers> labels{};
            for(unsigned i=0;i<seats.size();++i) {
                const auto& seat=seats[i];
                auto& slot=labels[i];
                slot.label=seat.device?"PAD":seat.keyboard==BattleKeys::wasd?"WASD":"ARROWS";
                slot.label+=" / ";
                slot.label+=seat.car==PlayerCar::rally_truck?"TRUCK":car_labels.at(unsigned(seat.car));
                slot.ready=seat.ready;
            }
            const auto seconds=std::to_string(std::chrono::ceil<std::chrono::seconds>(remaining).count());
            const bool paused_timer=!confirmed && remaining<join_window;
            const std::string status=confirmed?(seats.size()<2?"WAITING FOR P2":"STARTING IN "+seconds):
                paused_timer?"PAUSED WITH "+seconds+"S":seats.empty()?"P1 JOIN TO CONFIRM":"P1 CONFIRM TRACK";
            const int bar=(confirmed && seats.size()>=2) || paused_timer?int(220*std::chrono::duration<double>(remaining)/join_window):0;
            std::string label(tracks[course].name.begin(),tracks[course].name.end());
            for(auto& c:label)if(c>='a' && c<='z')c=char(c-'a'+'A');
            host.presenter->render_course_map(art.draw(label,std::span(labels).first(seats.size()),
                car_labels.at(unsigned(cpu_car)),bar,status,confirmed));
        }
        if(game_closing || keys.quit)return;
        if(seats.size()>=2)
            play_local_race(host,rom,tracks[course],seats[0].car,seats[1].car,false,controller,
                            DrivingPhysics::original,false,seats);
        else
            play_local_race(host,rom,tracks[course],first,cpu_car,true,controller);
    }
}

void local_course_board(GameHost& host,const srf::Rom& rom,bool battle,srf::PlayerCar first,
                        const std::filesystem::path& controller,const srf::Gamepad* menu_pad,bool custom_content) {
    if(battle){battle_lobby(host,rom,first,controller,menu_pad,custom_content);return;}
    while(!game_closing && game_result(host,{L"Test Run",L"Practice course",
        L"Drive three laps of the practice course in the 4WD.\r\n\r\nR restarts the run. Esc returns here.",L"Drive",L"Back"},
        [](unsigned,srf::GameResultPage&){}))
        play_local_race(host,rom,srf::practice_course,first,srf::PlayerCar::coupe,true,controller);
}
}
