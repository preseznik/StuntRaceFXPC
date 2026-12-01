#define wmain preview_application_entry
#include "../src/preview.cpp"
#undef wmain
#include <tuple>
#include <SDL3/SDL_gamepad.h>

void verify_test_runtime();
ID3D11Texture2D* test_hud_texture();
void reset_test_runtime(bool);
void hide_test_headset_once();
void require_test_runtime_manifest();
float test_refresh_request();
namespace {
void verify(bool ok,const char* message){if(!ok)throw std::runtime_error(message);}
void runtime_fallback() {
    reset_test_runtime(false);
    _wputenv_s(L"XR_RUNTIME_JSON",L"");
    _wputenv_s(L"SRF_OPENXR_CANDIDATES",L"no-headset.json\nother-runtime.json");
    hide_test_headset_once();
    {
        std::ostringstream log;
        srf::vr::Drive drive(log);
        verify(drive.device()!=nullptr && log.str().find("OpenXR runtime: Windows default")!=std::string::npos &&
               log.str().find("OpenXR runtime manifest")==std::string::npos,"A briefly unavailable headset should keep the default runtime");
    }
    reset_test_runtime(false);
    require_test_runtime_manifest();
    {
        std::ostringstream log;
        srf::vr::Drive drive(log);
        const auto report=log.str();
        const auto unavailable=report.find("OpenXR runtime: Windows default");
        const auto no_headset=report.find("OpenXR runtime manifest: no-headset.json");
        const auto detected=report.find("OpenXR runtime manifest: other-runtime.json");
        verify(drive.device()!=nullptr && unavailable<no_headset && no_headset<detected &&
               detected<report.find("Headset Test headset"),"OpenXR did not continue to a runtime with a headset");
    }
    reset_test_runtime(false);
    require_test_runtime_manifest();
    _wputenv_s(L"XR_RUNTIME_JSON",L"no-headset.json");
    std::ostringstream log;
    bool failed=false;
    try {srf::vr::Drive drive(log);}
    catch(const std::runtime_error&) {failed=true;}
    verify(failed && log.str().find("other-runtime.json")==std::string::npos,"OpenXR replaced the explicit override");
    _wputenv_s(L"XR_RUNTIME_JSON",L"");
    _wputenv_s(L"SRF_OPENXR_CANDIDATES",L"");
    reset_test_runtime(false);
}

void headset_cameras(srf::vr::Drive& drive,const srf::World& world,const srf::Rom& rom,
                     const srf::NativeRace& race,const srf::CourseScenery& scenery) {
    constexpr int test_player=7;
    srf::Gamepad input({},test_player);
    SDL_VirtualJoystickDesc descriptor{};
    SDL_INIT_INTERFACE(&descriptor);
    descriptor.type=SDL_JOYSTICK_TYPE_GAMEPAD;
    descriptor.naxes=SDL_GAMEPAD_AXIS_COUNT;descriptor.nbuttons=SDL_GAMEPAD_BUTTON_COUNT;
    descriptor.axis_mask=(1u<<SDL_GAMEPAD_AXIS_COUNT)-1;
    descriptor.button_mask=(1u<<SDL_GAMEPAD_BUTTON_COUNT)-1;
    struct VirtualPad {
        SDL_JoystickID id;
        ~VirtualPad(){if(id)SDL_DetachVirtualJoystick(id);}
    } virtual_pad{SDL_AttachVirtualJoystick(&descriptor)};
    verify(virtual_pad.id!=0,"Could not attach a virtual Xbox-style gamepad");
    const std::unique_ptr<SDL_Joystick,decltype(&SDL_CloseJoystick)> joystick(SDL_OpenJoystick(virtual_pad.id),SDL_CloseJoystick);
    verify(joystick && SDL_SetJoystickPlayerIndex(joystick.get(),test_player),"Could not select the VR test gamepad");
    for(auto trigger:{SDL_GAMEPAD_AXIS_LEFT_TRIGGER,SDL_GAMEPAD_AXIS_RIGHT_TRIGGER})
        verify(SDL_SetJoystickVirtualAxis(joystick.get(),trigger,-32768),"Could not neutralize the test trigger");
    input.poll(true);

    game_xr=&drive;
    for(auto look:{RaceLook::classic,RaceLook::n64,RaceLook::remastered}) {
        race_camera={};race_camera.enabled=true;race_camera.view=RaceCamera::bonnet;
        Renderer renderer(nullptr,drive.device(),0,RaceGraphics{look},race.course_id());
        renderer.load_textures(srf::extract_vehicle_sprites(rom));
        renderer.load_world(world,0);
        const auto target=renderer.make_target(320,240);
        std::vector<BYTE> previous;
        for(auto view:{RaceCamera::bonnet,RaceCamera::isometric,RaceCamera::chase,RaceCamera::far_chase,RaceCamera::cockpit}) {
            verify(race_camera.view==view,"The controller did not advance to the next VR camera");
            window_proc(nullptr,WM_KEYDOWN,'C',1L<<30);
            verify(race_camera.view==view,"Holding C repeatedly changed the VR camera");
            const auto poses=vehicle_poses(rom,race.racers(),race.racers(),race.player_index(),1,!race_camera.mounted());
            const auto& player=poses[race.player_index()];
            headset_race_camera(renderer,player,player.heading,{},race.course_id());
            renderer.load_race_world(world,poses,rom,race,scenery);
            const float ipd=renderer.normalized_distance(2.88f);
            renderer.render_eye(target,SceneEye{{-ipd,0,0}});
            auto left=renderer.readback_bgra(target);
            renderer.render_eye(target,SceneEye{{ipd,0,0}});
            verify(left!=renderer.readback_bgra(target),"A VR camera lost stereo separation");
            verify(left!=previous,"Two VR cameras produced the same view");
            previous=std::move(left);
            verify(SDL_SetJoystickVirtualButton(joystick.get(),SDL_GAMEPAD_BUTTON_NORTH,true),"Could not press Xbox Y");
            cycle_race_camera(input.poll(true).cycle_camera);
            const auto next=race_camera.view;
            cycle_race_camera(input.poll(true).cycle_camera);
            verify(next!=view && race_camera.view==next,"A press of Xbox Y must cycle exactly once");
            verify(SDL_SetJoystickVirtualButton(joystick.get(),SDL_GAMEPAD_BUTTON_NORTH,false),"Could not release Xbox Y");
            input.poll(true);
        }
        verify(race_camera.view==RaceCamera::bonnet,"The VR camera cycle did not wrap");
        window_proc(nullptr,WM_KEYDOWN,'C',0);
        verify(race_camera.view==RaceCamera::isometric,"Keyboard C no longer cycles the VR camera");
    }
    game_xr=nullptr;race_camera={};
    std::cout<<"Five stereo cameras selected by Xbox Y in all three graphics styles; keyboard C also cycles\n";
}

void forest_sprite_layers(ID3D11Device* device,const srf::Rom& rom) {
    constexpr auto course=srf::CourseId::kings_forest;
    Renderer renderer(nullptr,device,0,RaceGraphics{},course);
    const auto world=srf::extract_world(rom,srf::extract_course_scene(rom,course));
    const std::array textures{srf::WorldSprite{0x9971,0,1,1,0,{0xff0000ff}},
                              srf::WorldSprite{0x9973,0,1,1,0,{0xff00ff00}}};
    renderer.load_textures(textures);
    renderer.load_world(world,0);
    const auto center=renderer.normalize_world({0,-4000,0});
    controls.target_x=center[0];controls.target_y=center[1];controls.target_z=center[2];
    controls.yaw=.3f;controls.pitch=0;controls.distance=renderer.normalized_distance(1400);
    const auto target=renderer.make_target(320,240);
    const float ipd=renderer.normalized_distance(2.88f);
    std::array sprites{srf::ScenerySprite{1,{0,-4000,0},0x9971,600},srf::ScenerySprite{1,{0,-4000,0},0x9973,600}};
    const auto capture=[&](float x) {
        renderer.load_world(world,0,{},nullptr,{},{},{},{},sprites);
        renderer.render_eye(target,SceneEye{{x,0,0}});
        return renderer.readback_bgra(target);
    };
    for(float x:{-ipd,ipd}) {
        const auto first=capture(x);
        std::swap(sprites[0],sprites[1]);
        const auto second=capture(x);
        const auto p=(120*320+160)*4;
        verify(first[p+1]>200 && first[p+2]<40 && second[p+1]>200 && second[p+2]<40,
               "King's Forest crown and trunk fought over depth in a stereo eye");
    }
    std::cout<<"King's Forest crown wins the overlap in both eyes and both draw orders\n";
}
void forest_gantry_clearance(ID3D11Device* device,const srf::Rom& rom) {
    constexpr auto course=srf::CourseId::kings_forest;
    constexpr unsigned gantry=0xac9c;
    const auto world=srf::extract_world(rom,srf::extract_course_scene(rom,course));
    const auto placement=std::ranges::find(world.instances,gantry,&srf::WorldInstance::visual_descriptor);
    auto reference=world;
    const auto model=std::ranges::find(reference.models,gantry,&srf::WorldModel::descriptor_address);
    verify(placement!=world.instances.end() && model!=reference.models.end(),"King's Forest gantry fixture missing");
    for(auto& pose:model->frames)for(auto& vertex:pose)
        if(std::abs(vertex.x)==1920)vertex.x=vertex.x<0?-1896:1896;

    Renderer renderer(nullptr,device,0,RaceGraphics{},course);
    renderer.set_course_colors(srf::generated::course_packages[static_cast<unsigned>(course)]);
    renderer.load_world(world,0);
    const auto center=renderer.normalize_world({float(placement->position.x),-280.f,float(placement->position.z)});
    controls.target_x=center[0];controls.target_y=center[1];controls.target_z=center[2];
    controls.yaw=0;controls.pitch=0;controls.distance=renderer.normalized_distance(2800);
    const auto target=renderer.make_target(640,360);
    const float ipd=renderer.normalized_distance(2.88f);
    const auto capture=[&](const srf::World& geometry,float x) {
        renderer.load_world(geometry,0);
        renderer.render_eye(target,SceneEye{{x,0,0}});
        return renderer.readback_bgra(target);
    };
    for(float x:{-ipd,ipd}) {
        const auto actual=capture(world,x);
        verify(actual==capture(reference,x),"Classic gantry legs did not clear the guardrails in a stereo eye");
    }
}
void desktop_limits(){
    for(unsigned rate:{60,120}){
        DesktopFrameLimit limit(rate);
        const auto start=std::chrono::steady_clock::now();
        for(int i=0;i<24;++i)limit.wait();
        const auto seconds=std::chrono::duration<double>(std::chrono::steady_clock::now()-start).count();
        verify(seconds>=23.9/rate,"Desktop frame cap presented early");
        std::cout<<"Desktop "<<rate<<" FPS pacer, measured "<<24/seconds<<" Hz\n";
    }
}
void desktop_upscaling(const srf::World& world,const srf::Rom& rom,const srf::NativeRace& race,
                       const srf::CourseScenery& scenery) {
    constexpr unsigned width=381,height=247;
    controls.width=320;controls.height=240;
    const std::vector<std::uint32_t> upper(208*128);
    std::vector<std::uint32_t> panel(256*40);
    for(std::size_t i=0;i<panel.size();++i)panel[i]=(i%2)?0xff1010f0u:0xfff01010u;
    std::array<std::vector<BYTE>,3> frames;
    std::size_t index=0;
    for(auto mode:{Upscaler::off,Upscaler::bilinear,Upscaler::fsr1}) {
        Renderer renderer(nullptr,nullptr,0,{.look=RaceLook::remastered,.msaa=4,.upscaler=mode});
        renderer.set_course_colors(srf::generated::course_packages[static_cast<unsigned>(race.course_id())]);
        renderer.load_textures(srf::extract_vehicle_sprites(rom));
        renderer.load_backdrop(srf::extract_course_backdrop(rom,race.course_id()));
        load_bonnet_pose(renderer,world,rom,race,scenery,race.racers());
        renderer.render();
        renderer.resize(width,height);
        renderer.set_bonus_overlay(upper,15,1,40,panel);
        renderer.render();
        auto& output=frames[index++];
        output=renderer.readback_bgra();
        verify(output.size()==width*height*4,"Upscaler changed desktop output size after resize");
        const auto dashboard=output.end()-width*32*4;
        verify(std::ranges::find(dashboard,output.end(),BYTE{240})!=output.end(),"Dashboard was not drawn");
        verify(std::equal(dashboard,output.end(),frames[0].end()-width*32*4),"Upscaler filtered the desktop dashboard");
    }
    verify(frames[0]!=frames[1] && frames[1]!=frames[2],"Upscaling modes rendered identical scenes");
}
void refresh_settings(){
    for(auto [extension,preferred,expected]:{std::tuple{true,120u,120},std::tuple{true,72u,0},std::tuple{false,120u,0}}){
        reset_test_runtime(extension);
        std::ostringstream log;srf::vr::Drive drive(log,preferred,75);
        int draws=0;
        drive.run([]{return true;},[](int64_t,bool){return srf::vr::Display{};},
                  [&](ID3D11Texture2D* texture,DXGI_FORMAT,const auto&){
                      D3D11_TEXTURE2D_DESC d{};texture->GetDesc(&d);
                      verify(d.Width==576 && d.Height==384,"75% eye size");++draws;
                  });
        verify(draws==12 && test_refresh_request()==expected,"Unsupported or available headset refresh handling");
        verify(log.str().find("Headset Test headset")!=std::string::npos,"Runtime-reported headset missing from VR diagnostics");
        verify(!test_hud_texture(),"Hidden HUD allocated a swapchain");
    }
    reset_test_runtime(false);
}
void full_races(const srf::Rom& rom){
    auto tape=read_inputs(std::filesystem::path(SRF_TEST_FIXTURES)/"easy_ride_clean_inputs.csv");
    srf::NativeRace race(rom,srf::PlayerCar::four_wd,srf::CourseId::easy_ride);
    const auto grid=race.racers();
    std::array<srf::Vehicle,4> reference{};unsigned finish_clock{};
    for(int rate:{60,90,120,0}){
        race.reset();srf::vr::BonnetMotionClock clock;srf::RaceAudioState sound{};
        srf::NativeRace baseline(rom);
        auto midpoint=grid,previous=grid;
        std::array<float,3> last_position{};
        unsigned distinct_positions=0;
        verify(grid[0].body.words==race.racers()[0].body.words && race.phase()==0,"Restart grid");
        int64_t now=1000000000;size_t i=0;int frames=0;
        verify(!clock.advance(now,true,[]{throw std::runtime_error("Initial phase ran early");}),"Initial clock");
        unsigned extra_poses=0;
        bool half=false;
        while(i<tape.size() || half){
            constexpr int jitter[]{7000000,16000000,11000000,8000000};
            now+=rate?1000000000/rate:jitter[frames%4];++frames;
            half=clock.advance(now,true,[&]{
                verify(i<tape.size(),"Extra native phase");
                previous=race.racers();
                const auto& before=previous[race.player_index()].body;
                srf::RaceAudioOutput events;
                auto input=srf::prepare_player_input(sound,race.racers()[race.player_index()].body,tape[i].buttons,race.countdown_active(),events);
                race.step(input,tape[i].ticks,std::nullopt,&midpoint);baseline.step(input,tape[i].ticks);++i;
                for(unsigned j=0;j<4;++j){
                    verify(race.racers()[j].body.words==baseline.racers()[j].body.words,"Midpoint changed car");
                    for(unsigned k=0;k<4;++k)verify(race.racers()[j].wheels[k].words==baseline.racers()[j].wheels[k].words,"Midpoint changed wheel");
                }
                const auto position=[](const srf::VehicleState& b){return std::array{b.word(0x1e),b.word(0x20),b.word(0x22)};};
                const auto mid=position(midpoint[race.player_index()].body);
                extra_poses+=mid!=position(before) && mid!=position(race.racers()[race.player_index()].body);
            });
            const float blend=(float(!half)+clock.blend())*.5f;
            const auto poses=vehicle_poses(rom,previous,race.racers(),race.player_index(),blend,false,nullptr,{},false,std::nullopt,&midpoint);
            const auto position=poses[race.player_index()].position;
            distinct_positions+=position!=last_position;
            last_position=position;
        }
        verify(distinct_positions>unsigned(frames)*.85,"Bonnet motion repeated at the native callback rate");
        verify(race.completion().finished && race.completion().acknowledged_laps==3,"Complete Easy Ride");
        if(rate==60){reference=race.racers();finish_clock=race.remaining_seconds();}
        for(size_t j=0;j<4;++j){
            verify(reference[j].body.words==race.racers()[j].body.words,"Render rate changed racer");
            for(int k=0;k<4;++k)verify(reference[j].wheels[k].words==race.racers()[j].wheels[k].words,"Render rate changed wheel");
        }
        verify(finish_clock==race.remaining_seconds(),"Finish clock differs");
        verify(now-1000000000>=int64_t(tape.size())*1000000000/14 &&
               now-1000000000<int64_t(tape.size())*1000000000/14+17000000,"Unexpected race duration");
        std::cout<<"Replay "<<rate<<" Hz ("<<frames<<" presents), "<<race.phase()<<" phases, "<<finish_clock<<" seconds left, "
                 <<extra_poses<<" distinct native midpoints, "<<distinct_positions<<" distinct displayed positions\n";
        verify(extra_poses>1000,"Driving rarely produced a distinct native midpoint");
    }
    srf::vr::RaceClock clock;clock.advance(1000000000,true);clock.advance(1060000000,true);
    verify(!clock.advance(1070000000,false) && !clock.advance(2070000000,true) &&
           !clock.advance(2110000000,true) && clock.advance(2150000000,true)==1,"Clock advanced during focus loss");
}
}
int wmain(int argc,wchar_t** argv){
    try{
        const auto path=argc>1?argv[1]:_wgetenv(L"SRF_ROM");if(!path)return 77;
        auto rom=srf::Rom::load(path);full_races(rom);desktop_limits();
        const auto out=argc>2?std::filesystem::path(argv[2]):std::filesystem::path();
        check(CoInitializeEx(nullptr,COINIT_MULTITHREADED),"COM");
        controls=Controls{};controls.world=controls.race=true;
        runtime_fallback();
        refresh_settings();
        srf::vr::Drive drive(std::cout);Renderer renderer(nullptr,drive.device());
        const auto world=srf::extract_world(rom);renderer.load_textures(srf::extract_vehicle_sprites(rom));renderer.load_world(world,0);
        srf::NativeRace race(rom,srf::PlayerCar::four_wd,srf::CourseId::easy_ride);
        srf::CourseScenery scenery(rom,race.course_id());
        const auto route=read_inputs(std::filesystem::path(SRF_TEST_FIXTURES)/"easy_ride_clean_inputs.csv");
        srf::RaceAudioState sound{};
        std::array<srf::Vehicle,4> midpoint,start;
        for(unsigned i=0;i<165;++i){
            srf::RaceAudioOutput events;
            auto previous=race.racers()[race.player_index()].body;
            start=race.racers();
            race.step(srf::prepare_player_input(sound,previous,route[i].buttons,race.countdown_active(),events),route[i].ticks,std::nullopt,&midpoint);
            scenery.step(previous,0);
        }
        auto surface=renderer.make_target(768,512);
        const auto capture=[&](const auto& cars){
            load_bonnet_pose(renderer,world,rom,race,scenery,cars);
            renderer.render_eye(surface,SceneEye{});return renderer.readback_bgra(surface);
        };
        const auto first=capture(start),middle=capture(midpoint),complete=capture(race.racers());
        verify(middle!=first && middle!=complete,"The native midpoint did not reach the rendered bonnet camera");
        srf::GridCountdownArt art(rom,race.course_id(),srf::PlayerCar::four_wd);
        std::vector<std::uint32_t> pixels(208*128);
        int frame=-2,draws=0;
        std::vector<BYTE> centered[2];
        drive.run([]{return true;},[&](int64_t,bool focused){
            ++frame;verify(focused==(frame>0 && frame!=4 && frame!=5),"Focus or tracking handling");
            draw_driving_hud(renderer,art,pixels,race,0,frame!=2);
            return srf::vr::Display{renderer.headset_hud,frame==2};
        },[&](ID3D11Texture2D* t,DXGI_FORMAT format,const srf::vr::Eye& eye){
            const int side=draws++%2;
            if(frame==1 || frame==3)verify(std::abs(eye.meters[0]-(side?.032f:-.032f))<.001f && std::abs(eye.meters[1])<.001f && std::abs(eye.orientation[1])<.001f,"Seat origin, height or IPD");
            if(frame==2)verify(eye.meters[0]>.08f && eye.orientation[1]<-.1f,"Tracked translation and handedness");
            auto target=renderer.make_target(768,512,t,format);
            renderer.render_eye(target,bonnet_eye(renderer,eye));auto pixels=renderer.readback_bgra(target);
            if(frame==1){
                centered[side]=pixels;
                if(!out.empty())Renderer::write_png(out/(side?"right.png":"left.png"),pixels,768,512);
            }else if(frame==2)verify(pixels!=centered[side],"Head tracking did not move eye view");
            else if(frame==3)verify(pixels==centered[side],"Recenter did not restore seat");
        });
        verify_test_runtime();verify(centered[0]!=centered[1],"Stereo eyes identical");
        SceneTarget panel{256,224,test_hud_texture()};
        auto hud=renderer.readback_bgra(panel,true);
        for(unsigned y=0;y<224;++y)for(unsigned x=0;x<256;++x){
            const auto i=y*256+x,rgba=renderer.headset_hud[i];
            verify(hud[i*4]==((rgba>>16)&255) && hud[i*4+1]==((rgba>>8)&255) &&
                   hud[i*4+2]==(rgba&255) && hud[i*4+3]==(rgba>>24),"Compositor changed cartridge HUD pixels");
        }
        if(!out.empty())Renderer::write_png(out/"hud.png",hud,256,224);
        std::cout<<"Stereo, head motion, seated recenter, compositor HUD, tracking loss and shutdown passed\n";
        headset_cameras(drive,world,rom,race,scenery);
        forest_sprite_layers(drive.device(),rom);
        forest_gantry_clearance(drive.device(),rom);
        desktop_upscaling(world,rom,race,scenery);
        std::cout<<"Remastered upscaling, resize and native-resolution dashboard passed\n";
        return 0;
    }catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
}
