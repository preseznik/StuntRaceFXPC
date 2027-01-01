// Render the same stretch of road on either side of a local-coordinate rebase.
#define wmain preview_application_entry
#include "../src/preview.cpp"
#undef wmain
#include "adventure_bank_drives.hpp"
#include "adventure_ramp_drives.hpp"

int wmain(int argc,wchar_t** argv) try {
    const auto path=_wgetenv(L"SRF_ROM");
    if(!path)return 77;
    CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED);
    const auto rom=srf::Rom::load(path);
    if(argc>1 && std::wstring_view(argv[1])==L"--ramps")return ramp_drives::survey(rom,std::cout);
    adv::Island island(rom);
    {
        const auto half=blend_driver({{0,0},10,65520},{{40,60},20,16},.5);
        if(half.p.x!=20 || half.p.z!=30 || half.y!=15 || half.yaw!=0)
            throw std::runtime_error("rival interpolation or heading wrap");
        // 14 Hz physics, 20 Hz LAN snapshots and a 60 Hz display.
        RemoteDriver motion;
        adv::DriverState peer{};peer.level=1;
        double last=0;
        for(unsigned frame=0;frame<180;++frame){
            if(frame%3==0)peer.x=int(frame*adv::hz/60)*100;
            const auto pose=motion.update(peer,frame/60.);
            if(frame>20 && (pose.p.x<=last || pose.p.x-last>40 || pose.p.x>peer.x))
                throw std::runtime_error("LAN rival stalled or jumped between packets");
            last=pose.p.x;
        }
        peer.event=adv::site_count;peer.x=100;
        if(motion.update(peer,3.).p.x!=100)throw std::runtime_error("LAN grid smeared");
        peer.x=10000;
        if(motion.update(peer,3.01).p.x!=10000)throw std::runtime_error("LAN reset smeared");
    }
    {
        // Same edges as Gamepad::poll_frontend. No keyboard shortcuts.
        GameHost host;
        host.look=RaceLook::remastered;
        IslandPause menu;
        constexpr unsigned up=0x0800,down=0x0400,right=0x0100,a=0x8000;
        const auto press=[&](unsigned edge,bool roaming=true){
            return menu.update(host,edge,roaming,false,rom,nullptr);
        };
        adv::Profile driver;
        menu.open(driver,island,island.sites[adv::ferry],adv::coupe);press(a);
        if(menu.page!=IslandPause::events || !menu.selected() || menu.selected()->goal()!=adv::site_count ||
           press(a)!=IslandPause::route || press(a,false)!=IslandPause::none)throw std::runtime_error("Easy Ride GPS");
        press(0x10);
        if(!menu.history || menu.selected() || press(a)!=IslandPause::none)throw std::runtime_error("empty Completed tab");
        press(right);
        if(!menu.cups || menu.selected()->goal()!=adv::site_count)throw std::runtime_error("Cups tab");
        press(up);
        if(menu.selected()->goal()!=adv::finale_start || press(a)!=IslandPause::none)throw std::runtime_error("locked finale");
        press(down);press(down);
        if(menu.selected()->goal()!=adv::sound_start || press(a)!=IslandPause::route)throw std::runtime_error("cup GPS");
        press(0x10);
        if(menu.history || menu.cups || menu.selected()->goal()!=adv::site_count)throw std::runtime_error("recommended tab");
        driver.finish_circuit(0,1234,1);
        driver.reward(adv::ferry_dash,100);
        menu.open(driver,island,island.sites[adv::garage],adv::coupe);press(0x200);press(a);
        if(menu.page!=IslandPause::profile)throw std::runtime_error("Profile unreachable");
        press(a);
        if(!menu.history || menu.completed.size()!=2 || menu.selected()->record!=1234 ||
           menu.selected()->prize.bux!=155)throw std::runtime_error("completed records or repeat payout");
        press(0x80);
        if(menu.page!=IslandPause::home || press(0x80)!=IslandPause::resume)throw std::runtime_error("pause back");
        press(down);press(a);
        if(menu.page!=IslandPause::settings)throw std::runtime_error("Settings unreachable");
        press(down);
        if(menu.row!=IslandPause::music)throw std::runtime_error("D-pad selected hidden Classic option");
        press(a);
        if(menu.music_on)throw std::runtime_error("A did not mute the music");
        press(a);press(right);press(a);
        if(!menu.music_on || menu.song!=1)throw std::runtime_error("D-pad music skip");
        for(auto action:{IslandPause::wheel,IslandPause::party,IslandPause::atlas,IslandPause::reset,
                         IslandPause::leave,IslandPause::resume}){
            press(down);
            if(menu.row!=action || press(a)!=action)throw std::runtime_error("unreachable pause action");
        }
        press(up);
        if(menu.row!=IslandPause::leave)throw std::runtime_error("D-pad wrap");
        menu.row=IslandPause::music;
        press(down,false);
        if(menu.row!=IslandPause::atlas)throw std::runtime_error("race allowed free-drive actions");
        driver.xp=3900;
        menu.open(driver,island,adv::challenges[11].start,adv::f_type);
        if(menu.selected()->goal()!=challenge_destination+11)throw std::runtime_error("local drift recommendation");
        driver.records[11]=50;
        menu.open(driver,island,adv::challenges[11].start,adv::f_type);
        if(menu.selected()->goal()!=challenge_destination+12)throw std::runtime_error("finish Kasumi cup");
        driver.fleet|=1u<<adv::helicopter;
        menu.open(driver,island,island.sites[adv::garage],adv::helicopter);
        if(!menu.selected()->flight() || menu.selected()->job()!=0)throw std::runtime_error("Airflap recommendation");
    }
    {
        const auto bank=srf::extract_easy_ride_audio(rom);
        srf::MusicRenderer radio(bank);
        std::vector<std::int16_t> pcm(64000),previous;
        for(auto course:IslandPause::songs){
            auto next=srf::extract_course_audio(rom,course);
            radio.play_music({next.music_base,std::move(next.music)});
            radio.render(pcm);
            if(pcm==previous || std::ranges::all_of(pcm,[](auto sample){return !sample;}))
                throw std::runtime_error("silent or repeated radio song");
            previous=pcm;
        }
        radio.set_music_enabled(false);
        const auto stopped=radio.ticks();
        radio.render(pcm);
        if(radio.ticks()!=stopped)throw std::runtime_error("music did not stop");
        radio.set_music_enabled(true);radio.render(pcm);
        if(radio.ticks()==stopped)throw std::runtime_error("music did not resume");
    }
    const std::filesystem::path output=argc>1?argv[1]:L"";
    if(!output.empty())std::filesystem::create_directories(output);
    for(unsigned i=0;i<island.circuits.size();++i){
        const auto imported=adv::circuit_world(rom,i);
        if(i<srf::courses.size()){
            if(srf::sha256(srf::encode_world(imported))!=srf::generated::course_packages[i].world_sha256)
                throw std::runtime_error("Adventure course geometry differs from the standalone package");
        }else if(i<adv::main_circuit_count){
            auto original=srf::extract_world(rom);
            srf::add_custom_models(original,srf::CourseId(i));
            const bool locations=std::ranges::equal(original.instances,imported.instances,[](const auto& a,const auto& b){
                return a.command_offset==b.command_offset && a.visual_descriptor==b.visual_descriptor &&
                    a.yaw==b.yaw && a.position==b.position && a.opcode==b.opcode && a.sign_phase==b.sign_phase;
            });
            const bool meshes=std::ranges::equal(original.models,imported.models,[](const auto& a,const auto& b){
                return a.descriptor_address==b.descriptor_address && a.frames==b.frames &&
                    std::ranges::equal(a.primitives,b.primitives,[](const auto& l,const auto& r){
                        return l.indices==r.indices && l.attributes==r.attributes;
                    });
            });
            if(!locations || !meshes)throw std::runtime_error("Custom track scene changed");
        }else{
            const unsigned id=adv::local_scene_index(i);
            srf::Scene scene;
            if(id>=20 && id<=22)scene=srf::SpeedBonus(rom,srf::SpeedClass(id-20)).scene();
            else{
                const auto local=id==27?srf::practice_course:srf::battle_courses.at(id-16);
                scene=srf::LocalRace(rom,local,srf::PlayerCar::coupe,srf::PlayerCar::four_wd,false).scene();
            }
            if(srf::encode_world(srf::extract_world(rom,scene))!=srf::encode_world(imported))
                throw std::runtime_error("Local track scene changed");
        }
    }
    adv::Session session{island,{},std::nullopt,0,0,{}};
    adv::Drive drive(rom,island,session.profile);
    controls.width=960;controls.height=540;controls.world=controls.race=true;race_camera.enabled=true;
    RaceGraphics graphics{};graphics.look=RaceLook::remastered;
    graphics.ray_shadows=argc>2 && std::wstring_view(argv[2])==L"--ray-shadows";
    GameHost desktop;
    desktop.look=graphics.look;
    auto& renderer=desktop.presenter.emplace(nullptr,nullptr,0,graphics);
    IslandCourseView view(rom,drive);
    view.select(renderer,nullptr);
    unsigned scenery_tick=0;
    bool scenery_only=false;
    adv::Traffic traffic;
    adv::SharedWorld shared;
    adv::Front front;
    const auto draw=[&](adv::Point origin,const char* label,double lowered=1.,bool public_only=false){
        const auto* venue=public_only?nullptr:session.race?&island.circuits[session.race->id]:island.venue_at(drive.position(),52000);
        if(venue!=view.course())view.select(renderer,venue);
        if(venue)origin=venue->origin;
        const auto& car=drive.vehicle();
        auto pose=vehicle_pose(rom,car,car,true,1,std::uint8_t(car.body.word(0x24)>>8));
        pose.trim=session.profile.trim();
        IslandScenery scenery(island,origin,renderer.trace_course() && !venue,venue?venue->datum:0.);
        scenery.install(renderer,venue!=nullptr,&drive);
        scenery.localize(pose,drive.origin());
        std::vector<RenderVehicle> poses{pose};
        if(session.race || session.sprint)for(unsigned i=0;i<3;++i){
            const auto at=session.race?session.race->opponent(island,i):session.sprint_opponent(i);
            const auto v=drive.rival(i,at);
            auto rival=vehicle_pose(rom,v,v,false,1,std::uint8_t(car.body.word(0x24)>>8));
            scenery.localize(rival,at.p);poses.push_back(std::move(rival));
        }
        auto actors=scenery.actors(session,lowered,scenery_tick,&drive,&front,true);
        // Isolate waterfall spray from moving sunlight and shadows in the visibility test.
        renderer.island_weather(front,scenery_only?0:scenery_tick);
        if(session.pursuit && adv::showcase(*session.active))shared.schedule.advance(*session.active,session.showdown_clock());
        else actors=scenery.with_traffic(actors.size(),traffic.cars(),1.,drive.position());
        actors=scenery.with_life(actors.size(),shared,drive.ferry_clock(),1.,drive.position());
        if(drive.rescue())actors=scenery.with_rescue(actors.size(),*drive.rescue(),0,poses.front());
        else scenery.seat(poses);
        view.draw(renderer,scenery_only?std::span<RenderVehicle>{}:std::span(poses),drive,actors,bool(session.race));
        chase_camera(renderer,poses.front(),pose.heading,view.camera_surface(),view.camera_course());
        if(drive.rescue())scenery.rescue_camera(renderer,poses.front());
        else if(session.pursuit_finished())scenery.showdown_camera(renderer,session,0.);
        else scenery.clear_chase(renderer,poses.front(),lowered);
        renderer.render();
        if(!output.empty())renderer.screenshot(output/(std::string(label)+".png"));
        return renderer.readback_bgra();
    };
    if(argc>2 && std::wstring_view(argv[2])==L"--missions"){
        session.profile.xp=3900;
        IslandBoard board;
        race_camera.view=RaceCamera::chase;
        for(auto e:adv::missions){
            if(!session.start(e))throw std::runtime_error(adv::event_names[e]);
            session.reset(drive);
            while(session.countdown())session.tick(drive.position(),&drive);
            board.event_hud(renderer,session,{},0,session.elapsed,0);
            draw(drive.origin(),adv::event_names[e]);
            if(e==adv::avalanche || e==adv::eruption){
                // Look back at the front as it approaches a stationary car.
                const auto grid=island.on_sprint(e,0,0);
                drive.spawn(grid.p,grid.yaw+32768,int(grid.y));
                for(unsigned i=0;i<session.deadline(e)/8;++i)session.tick(drive.position(),&drive);
                board.event_hud(renderer,session,{},0,session.elapsed,0);
                draw(drive.origin(),e==adv::avalanche?"snow-front":"lava-front");
            }
            session.cancel();renderer.pause_panel.clear();
        }
        for(auto e:{adv::train_dash,adv::jet_dash}){
            const auto label=adv::event_names[e];
            if(!session.start(e))throw std::runtime_error(label);
            session.reset(drive);
            IslandScenery scenery(island,drive.origin(),false);
            while(session.countdown())session.tick(drive.position(),&drive);
            bool captured=false;
            for(unsigned t=0;t<session.deadline(e) && !session.pursuit_finished();++t){
                drive.step(0x410,0,nullptr,&scenery.contacts());
                session.tick(drive.position(),&drive);
                if(!captured && (e==adv::train_dash?t==46:drive.vehicle().body.word(0x44)>=4)){
                    board.event_hud(renderer,session,{},0,t,0);
                    draw(drive.origin(),label);
                    captured=true;
                }
            }
            if(!captured || !session.pursuit_finished() || !session.pursuit->won)throw std::runtime_error(label);
            for(unsigned i=0;i<(e==adv::train_dash?14:7);++i){
                drive.step(0x40,0,nullptr,&scenery.contacts());
                session.tick(drive.position(),&drive);
            }
            board.event_hud(renderer,session,{},0,session.elapsed,0);
            draw(drive.origin(),(std::string(label)+"-win").c_str());
            session.cancel();renderer.pause_panel.clear();
        }
        return 0;
    }
    const bool lighting=argc>2 && std::wstring_view(argv[2])==L"--night";
    if(!output.empty() && !lighting){
        race_camera.view=RaceCamera::chase;
        const auto shot=[&](adv::Point p,adv::Point target,const char* label){
            const auto v=target-p;
            drive.spawn(p,std::uint16_t(int(-std::atan2(v.x,v.z)*65536./6.28318530718)));
            draw(drive.origin(),label,drive.bridge_position(),true);
        };
        if(argc>2 && std::wstring_view(argv[2])==L"--collection"){
            auto& p=session.profile;
            p.xp=3900;p.credits=1500;
            if(!p.purchase(adv::comet))throw std::runtime_error("dealer car missing");
            for(auto barn:adv::barns){
                shot(barn.door-adv::Point{3600,0},barn.door,barn.car==adv::dusk?"orchard":"mirror");
                if(!p.find_barn(barn.door))throw std::runtime_error("barn car missing");
            }
            const auto& road=island.sprints.front();
            for(auto id:{adv::comet,adv::pine_scout,adv::dusk}){
                p.cars[id].trim={adv::rally,unsigned(id-adv::comet+1),unsigned(id-adv::comet+1),2};
                if(!drive.switch_to(id))throw std::runtime_error("Vehicle wheel failed");
                shot(road.at(8000),road.at(10500),adv::offers[id].name);
            }
            return 0;
        }
        if(argc>2 && std::wstring_view(argv[2])==L"--cups"){
            auto& p=session.profile;
            p.xp=3900;
            p.best[adv::sound_sprint]=100;
            p.circuit_best[0]=p.circuit_best[6]=100;
            p.records[9]=p.records[10]=p.records[11]=p.records[12]=100;
            for(auto item:{adv::classic_gt,adv::dune_buggy,adv::drift_rs}){
                if(!drive.switch_to(item) || !n64::original_player_shell(drive.vehicle().custom_shell))
                    throw std::runtime_error("cup car body missing");
                const auto& road=island.sprints[item-adv::classic_gt];
                shot(road.at(8000),road.at(10500),adv::offers[item].name);
            }
            IslandPause menu;
            adv::Party solo;
            const auto cups=[&](unsigned row,const char* label){
                menu.open(p,island,drive.position(),p.selected);
                menu.page=IslandPause::events;menu.cups=true;menu.cursor=row;
                menu.draw(desktop,session,drive,solo);
                draw(drive.origin(),label,1.,true);
                renderer.pause_panel.clear();
            };
            cups(3,"whitecap");
            cups(9,"vale");
            p.best[adv::snow_rally]=100;p.records[3]=p.records[13]=350;
            menu.open(p,island,drive.position(),p.selected);
            if(menu.selected()->goal()!=adv::finale_start)throw std::runtime_error("finale recommendation");
            cups(10,"grand-tour");
            return 0;
        }
        shared.schedule.rail=adv::train_course.duration;
        const auto [gate,side]=adv::crossing_gate(false);
        shot(gate-adv::Point{side.z,-side.x}*2100,adv::train_course.finish,"life-rail");
        drive.sync_bridge(13*adv::hz);
        shot({0,2800},{0,7120},"life-ferry");
        shot(adv::vendors[1].bay+adv::Point{1800,0},adv::fishing_boat(1,0,shared.tick).p,"life-port");
        shared.schedule.flight=66*adv::hz;
        const auto gear=shared.schedule.plane().gear;
        shot(gear+adv::Point{6000,-5000},gear,"life-taxi");
        using Site=adv::RoadActivity;
        for(auto kind:{Site::works,Site::market,Site::wildlife}){
            for(const auto& site:island.activity){
                if(site.kind!=kind || island.venue_at(site.p,52000))continue;
                const adv::Point offset{site.along.z*3100,-site.along.x*3100};
                const auto p=site.p+(island.road_clearance(site.p+offset)<island.road_clearance(site.p-offset)?offset:offset*(-1.));
                shot(p-site.along*1600,site.p,kind==Site::works?"life-works":kind==Site::market?"life-stall":"life-herd");
                break;
            }
        }
        shared={};drive.sync_bridge(0);
        if(argc>2 && std::wstring_view(argv[2])==L"--life")return 0;
    }
    {
        drive.spawn({0,-4900},0);
        race_camera.view=RaceCamera::chase;
        for(const auto look:{RaceLook::classic,RaceLook::n64,RaceLook::remastered}){
            RaceGraphics style{};style.look=look;
            Renderer screen(nullptr,nullptr,0,style);
            IslandCourseView scene(rom,drive);scene.select(screen,nullptr);
            IslandScenery terrain(island,drive.origin(),false,0.);
            terrain.install(screen,false,&drive);
            const auto frame=[&](adv::Front sky,unsigned tick,const char* name,bool parked=false){
                const auto& car=drive.vehicle();
                auto pose=vehicle_pose(rom,car,car,true,1,0);
                terrain.localize(pose,drive.origin());
                pose.parked=parked;
                screen.island_weather(sky,tick,false,island.biome_weights(drive.position()));
                const auto actors=terrain.actors(session,1.,tick,&drive,&sky,look==RaceLook::remastered);
                scene.draw(screen,std::span(&pose,1),drive,actors);
                chase_camera(screen,pose,pose.heading,scene.camera_surface(),scene.camera_course());
                screen.render();
                if(!output.empty())screen.screenshot(output/(std::string(name)+std::to_string(int(look))+".png"));
                return screen.readback_bgra();
            };
            adv::Front storm;storm.advance(147*adv::hz,drive.position(),0.);
            constexpr unsigned noon=180*adv::hz,night=720*adv::hz;
            const auto daylight=frame({},noon,"noon-");
            const auto dark=frame({},night,"night-");
            const auto brightness=[](const auto& pixels){
                double sum=0;
                for(std::size_t i=1;i<pixels.size()/5;i+=4)sum+=pixels[i];
                return sum;
            };
            if(brightness(dark)>.72*brightness(daylight))throw std::runtime_error("night sky is still bright");
            const auto parked=frame({},night,"parked-",true);
            std::size_t illuminated=0;
            for(std::size_t i=1;i<dark.size();i+=4)
                if(dark[i]>parked[i]+20)++illuminated;
            if(illuminated<500)throw std::runtime_error("headlights did not reach the road");
            if(lighting){
                frame({},540*adv::hz,"dusk-");
                frame({},900*adv::hz,"dawn-");
                IslandBoard hud;hud.quality(screen.modern_ui());
                screen.set_bonus_overlay(hud.gps(session,drive,adv::site_count,L"Easy Ride"),15,1,0,{});
                frame(storm,night,"night-rain-");
                adv::Front fog;fog.haze=1;
                frame(fog,night,"night-fog-");
                drive.spawn(adv::homes[0].exit+adv::Point{1800,850},24576);
                IslandScenery street(island,drive.origin(),false,0.);
                street.install(screen,false,&drive);
                auto pose=vehicle_pose(rom,drive.vehicle(),drive.vehicle(),true,1,0);
                street.localize(pose,drive.origin());
                screen.island_weather({},night);
                scene.draw(screen,std::span(&pose,1),drive,street.actors(session,1,night,&drive));
                chase_camera(screen,pose,pose.heading,scene.camera_surface(),scene.camera_course());
                screen.render();screen.screenshot(output/("homes-"+std::to_string(int(look))+".png"));
                drive.spawn({0,-4900},0);
                continue;
            }
            const auto clear=frame({},0,"clear-");
            IslandBoard board;
            const auto saved=session.profile;
            session.skills={};
            session.skills.update({{0,-8650},{0,-8190},false,false,false,false,true},session.profile);
            board.event_hud(screen,session,{},0,1,0);
            screen.set_bonus_overlay(board.gps(session,drive,challenge_destination,L"Roadside challenge"),15,1,0,{});
            const auto skills=frame({},0,"skills-");
            if(skills==clear)throw std::runtime_error("missing free-drive overlay");
            session.skills={};session.profile=saved;
            screen.clear_bonus_overlay();screen.pause_panel.clear();
            const auto rain=frame(storm,147*adv::hz,"tornado-");
            if(clear==rain)throw std::runtime_error("storm missing from island");
            const auto before=frame({},150*adv::hz,"before-");
            screen.fade_island_sky();
            screen.select_course(srf::CourseId::night_owl);
            screen.load_backdrop(srf::extract_course_backdrop(rom,srf::CourseId::night_owl));
            screen.set_environment({});
            const auto start=frame({},150*adv::hz,"start-");
            const auto mid=frame({},150*adv::hz+17,"blend-");
            const auto end=frame({},153*adv::hz,"end-");
            // Ignore moving actors and the road. The first frame should keep
            // the previous sky and the midpoint should differ from both skies.
            const auto changed=[](const auto& a,const auto& b){
                unsigned n=0;
                for(std::size_t i=0;i<a.size()/8;++i)if(std::abs(int(a[i])-int(b[i]))>5)++n;
                return n;
            };
            if(changed(before,start)>100 || changed(start,mid)<1000 || changed(mid,end)<1000)
                throw std::runtime_error("biome panorama snapped in style "+std::to_string(unsigned(look)));
            // Look past the outer wall towards the gantry. Classic used to show
            // the coastal shader's shade channel as a solid red hillside.
            const auto& c=island.circuits[0];
            const auto approach=island.on_circuit(0,c.length-19000,1400);
            drive.spawn(approach.p,approach.yaw+1200,int(approach.y));
            scene.select(screen,&c);
            IslandScenery banks(island,c.origin,false,c.datum,screen.coastal_trees());
            banks.install(screen,true,&drive);
            const auto& car=drive.vehicle();
            auto pose=vehicle_pose(rom,car,car,true,1,std::uint8_t(car.body.word(0x24)>>8));
            banks.localize(pose,drive.origin());
            screen.island_weather({},0);
            scene.draw(screen,std::span(&pose,1),drive,banks.actors(session,1.,0,&drive),true);
            chase_camera(screen,pose,pose.heading,scene.camera_surface(),scene.camera_course());
            screen.render();
            if(!output.empty())screen.screenshot(output/("easy-banks-"+std::to_string(int(look))+".png"));
            const auto pixels=screen.readback_bgra();
            unsigned red=0;
            for(unsigned y=0;y<controls.height;++y)for(unsigned x=0;x<controls.width/3;++x){
                const auto j=(y*controls.width+x)*4;
                if(pixels[j+2]>150 && pixels[j+1]<40 && pixels[j]<40)++red;
            }
            if(red>500)throw std::runtime_error("red terrain at Easy Ride");
            drive.spawn({0,-4900},0);
        }
    }
    if(lighting)return 0;
    const auto position=[&](adv::Road road,double chainage){
        const auto it=std::ranges::find_if(island.roads,[&](const auto& s){return s.road==road && s.chainage>=chainage;});
        if(it==island.roads.end())throw std::runtime_error("missing test road");
        const auto dir=it->b-it->a;
        drive.spawn(it->a,std::uint16_t(int(-std::atan2(dir.x,dir.z)*65536/6.28318530718)));
        for(unsigned i=0;i<18;++i)drive.step(0);
    };
    race_camera.view=RaceCamera::isometric;
    position(adv::highway,21000);
    const auto a=draw(drive.origin()-adv::Point{0,12000},"harbor-before",1.,true);
    const auto b=draw(drive.origin(),"harbor-after",1.,true);
    unsigned changed=0;
    for(std::size_t i=0;i<a.size();i+=4)
        if(std::max({std::abs(a[i]-b[i]),std::abs(a[i+1]-b[i+1]),std::abs(a[i+2]-b[i+2])})>16)++changed;
    std::cout<<"Visible pixels changed by the rebase: "<<changed<<" of "<<a.size()/4<<'\n';
    if(changed>a.size()/4/1000)throw std::runtime_error("Lighting or nearby geometry moved at the island rebase");
    // A shadow map captured at the first origin must match a fresh render at the second.
    renderer.load_textures(srf::extract_vehicle_sprites(rom));
    if(draw(drive.origin(),"harbor-fresh",1.,true)!=b)throw std::runtime_error("Stale island lighting after rebase");
    race_camera.view=RaceCamera::isometric;
    drive.spawn({-1250,adv::river_south-250},0);
    draw(drive.origin(),"river-crossing-down",1.);
    const auto raised=draw(drive.origin(),"river-crossing-up",0.);
    // Sample exposed water on both sides of the leaves in this fixed 960x540 view.
    for(auto [x,y]:{std::pair{490,235},std::pair{780,372}}){
        const auto offset=4*(y*960+x);
        if(raised[offset]<raised[offset+2]+30)throw std::runtime_error("Land covers the harbor river");
    }
    // Compare the actual start-line landmarks with an independent standalone render.
    race_camera.view=RaceCamera::chase;
    const auto& easy=island.circuits[0];
    const auto grid=easy.grid[0];
    drive.spawn(grid.p,grid.yaw,int(grid.y));
    const auto adventure=draw(drive.origin(),"easy-ride-free-roam");
    auto reference_graphics=graphics;
    reference_graphics.hour=unsigned(adv::island_hour(scenery_tick));
    Renderer reference(nullptr,nullptr,0,reference_graphics);
    reference.select_course(srf::CourseId::easy_ride);
    reference.use_classic_frame(rom);
    reference.set_course_colors(srf::generated::course_packages[0]);
    reference.load_textures(srf::extract_vehicle_sprites(rom));
    reference.load_backdrop(srf::extract_course_backdrop(rom,srf::CourseId::easy_ride));
    const auto world=srf::extract_world(rom);
    auto road=presentation_surfaces(world,srf::CourseId::easy_ride);
    srf::CourseScenery props(rom,srf::CourseId::easy_ride);
    srf::CourseEnvironment environment(rom,srf::CourseId::easy_ride);
    reference.set_environment(environment.presentation());
    const auto& car=drive.vehicle();
    auto pose=vehicle_pose(rom,car,car,true,1,std::uint8_t(grid.yaw>>8));
    const auto slot=*srf::extract_course_scene(rom,srf::CourseId::easy_ride).grid[0];
    const auto move=[&](auto& p){p[0]+=slot.position.x;p[1]-=float(easy.datum);p[2]+=slot.position.z;};
    move(pose.position);
    for(auto& wheel:pose.sprites)move(wheel.position);
    std::array cars{pose};road.seat_vehicles(cars,road.triangles);
    reference.load_world(world,0,cars,&rom,props.poses(),{},{},{},props.sprites());
    chase_camera(reference,cars.front(),pose.heading,road.camera_surface(srf::CourseId::easy_ride),srf::CourseId::easy_ride);
    reference.render();
    if(!output.empty())reference.screenshot(output/"easy-ride-standalone.png");
    const auto standalone=reference.readback_bgra();
    auto without_station=world;
    std::erase_if(without_station.instances,[](const auto& instance){return instance.visual_descriptor==n64::fuel_station;});
    reference.load_world(without_station,0,cars,&rom,props.poses(),{},{},{},props.sprites());
    reference.render();
    const auto background=reference.readback_bgra();
    const auto difference=[](const auto& a,const auto& b,std::size_t i){
        return std::max({std::abs(a[i]-b[i]),std::abs(a[i+1]-b[i+1]),std::abs(a[i+2]-b[i+2])});
    };
    unsigned matched=0,total=0;
    for(int y=65;y<205;++y)for(int x=35;x<420;++x){
        const auto i=(y*960+x)*4;
        if(difference(standalone,background,i)<40)continue;
        if(difference(standalone,adventure,i)<30)++matched;
        ++total;
    }
    std::cout<<"Fuel station match against standalone: "<<matched<<" of "<<total<<" landmark pixels\n";
    if(total<900 || matched<total*.90)throw std::runtime_error("Easy Ride fuel station differs from standalone");
    const auto overlook=[&](adv::Point uv,adv::Point look,const char* name){
        const auto eye=adv::from_atlas(uv),target=adv::from_atlas(look);
        const auto nearby=island.nearby(eye,20000);
        if(nearby.empty())throw std::runtime_error("missing scenic road");
        const auto closest=*std::ranges::min_element(nearby,{},[&](unsigned i){return adv::distance(eye,island.roads[i].a);});
        const auto& road=island.roads[closest];const auto v=target-road.a;
        drive.spawn(road.a,std::uint16_t(int(-std::atan2(v.x,v.z)*65536/6.28318530718)),int(island.deck(road.a,road,1)));
        draw(drive.origin(),name);
    };
    // Look along the GPS route, as a driver would, rather than at the landmark.
    const auto approach=[&](adv::Point uv,adv::Site site,const char* label){
        const auto route=island.route(adv::from_atlas(uv),island.sites[site]);
        if(route.size()<3)throw std::runtime_error("Missing approach to viewpoint");
        overlook(uv,adv::to_atlas(route[2]),label);
    };
    race_camera.view=RaceCamera::chase;
    const auto roadside=[&](adv::Point uv,double offset,const char* label){
        const auto p=adv::from_atlas(uv);
        const auto nearby=island.nearby(p,6000);
        if(nearby.empty())throw std::runtime_error("Missing road for shoulder view");
        const auto i=*std::ranges::min_element(nearby,{},[&](unsigned j){return adv::distance(p,island.roads[j].a);});
        const auto& s=island.roads[i];
        const auto v=s.b-s.a;
        const auto side=adv::Point{-v.z,v.x}*(1./adv::distance(s.a,s.b));
        const auto eye=(s.a+s.b)*.5+side*std::copysign(s.half_width(.5)+std::abs(offset),offset);
        const auto dir=v-side*(offset*.6);
        drive.spawn(eye,std::uint16_t(int(-std::atan2(dir.x,dir.z)*65536/6.28318530718)));
        for(int k=0;k<18;++k)drive.step(0);
        return draw(drive.origin(),label);
    };
    const auto meadow=roadside({188,790},620,"verge-meadow");
    // Compare the strip just below the edge line to the sunlit grass. An
    // unsupported ribbon casts a continuous dark stripe here at 960x540.
    for(auto [x,y]:{std::pair{715,262},std::pair{805,283},std::pair{905,305}})
        if(4*meadow[4*(y*960+x)+1]<3*meadow[4*(465*960+x)+1])
            throw std::runtime_error("Exposed shadow under the meadow road");
    if(!output.empty()){
        roadside({793,721},-640,"verge-vale");
        roadside({617,843},620,"verge-hill");
        roadside({617,843},-650,"verge-downhill");
        roadside({349,390},600,"verge-logging");
        roadside({1318,692},-620,"verge-flyover");
        roadside({560,203},-600,"verge-snow");
        roadside({1062,265},-630,"verge-ember");
        roadside({1020,574},570,"verge-river");
        const auto& c=island.circuits[0];
        const auto inbound=c.ramps.front().outward()*-1.;
        const auto entrance_yaw=std::uint16_t(int(-std::atan2(inbound.x,inbound.z)*65536/6.28318530718));
        drive.spawn(c.ramps.front().public_end,entrance_yaw);draw(drive.origin(),"easy-ride-bay");
        drive.spawn(c.parking(),entrance_yaw);draw(drive.origin(),"easy-ride-entry");
        drive.spawn(c.origin+adv::Point{-10930,-13568},0);
        for(int i=0;i<10;++i)drive.step(0);
        draw(drive.origin(),"easy-ride-bank");
        drive.spawn(c.parking(),32768);
        if(!session.enter_circuit(0,drive))throw std::runtime_error("could not grid the opponents");
        draw(drive.origin(),"easy-ride-grid");
        drive.spawn(c.ramps.front().public_end,entrance_yaw);draw(drive.origin(),"easy-ride-closed");
        IslandBoard board;
        const auto before=island.on_circuit(0,c.length-20),after=island.on_circuit(0,20);
        session.race->passed=2*c.count-1;session.race->countdown=0;session.race->ticks=173*adv::hz;
        drive.spawn(after.p,after.yaw,int(after.y));
        board.event_hud(renderer,session,{},0,0,0);
        draw(drive.origin(),"easy-ride-final-lap");
        if(!session.advance_race(drive,before.p))throw std::runtime_error("missed final gate");
        const auto finish=[&](const char* label){
            board.event_hud(renderer,session,{},0,0,0);
            return draw(drive.origin(),label);
        };
        const auto first=finish("easy-ride-finish-start");
        for(unsigned t=0;t<adv::hz;++t)session.advance_race(drive,after.p);
        if(first==finish("easy-ride-finish"))throw std::runtime_error("stationary finish overlay");
        for(unsigned t=adv::hz;t<adv::CircuitRace::celebration;++t)session.advance_race(drive,after.p);
        if(session.race)throw std::runtime_error("finish did not release to free drive");
        finish("easy-ride-released");
        for(const auto& f:c.deck_faces){
            const auto& v=f.vertices;
            if(!f.bank || std::ranges::min(v,{},&srf::Vertex::y).y>-2250)continue;
            drive.spawn(c.origin+adv::Point{(v[0].x+v[1].x+v[2].x)/3.,(v[0].z+v[1].z+v[2].z)/3.},0);
            for(unsigned t=0;t<14;++t)drive.step(0);
            draw(drive.origin(),"easy-ride-hill");
            break;
        }
        const auto& ridge=island.circuits[unsigned(srf::CourseId::sunset_valley)];
        drive.spawn(ridge.origin+adv::Point{26224,25504}+adv::Point{.152057,.988372}*650.,31176);
        for(unsigned t=0;t<18;++t)drive.step(0x10);
        draw(drive.origin(),"sunset-ridge-approach");
        for(unsigned i:{2u,6u,12u,14u,16u}){
            const auto& venue=island.circuits[i];
            const auto [x,z,y,yaw]=adventure_test::bank_drives[i];
            drive.spawn(venue.origin+adv::Point{double(x),double(z)},yaw,int(venue.datum)+y);
            for(unsigned t=0;t<(i==16?1u:8u);++t)drive.step(0x10);
            draw(drive.origin(),("imported-bank-"+std::to_string(i)).c_str());
        }
        drive.spawn({3200,6300},0);
        for(int i=0;i<42 && !drive.rescue();++i)drive.step(0x10);
        if(!drive.rescue())throw std::runtime_error("missing helicopter rescue");
        for(auto [t,name]:{std::pair{22u,"winch"},std::pair{49u,"airlift"},std::pair{71u,"set-down"}}){
            while(drive.rescue()->tick<t)drive.step(0);
            draw(drive.origin(),name);
        }
        while(drive.rescue())drive.step(0);
        if(!session.start(adv::sound_sprint))throw std::runtime_error("sprint start");
        session.reset(drive);
        board.event_hud(renderer,session,{},0,0,0);
        draw(drive.origin(),"sprint-start");
        session.cancel();renderer.pause_panel.clear();
        drive.spawn({0,-4800},0);
        for(unsigned i=0;i<16*adv::hz;++i)traffic.step(island,drive.position(),i,true);
        drive.spawn({0,3850},0);
        draw(drive.origin(),"traffic-queue",0.);
        for(unsigned i=16*adv::hz;i<23*adv::hz;++i)traffic.step(island,drive.position(),i%(21*adv::hz),true);
        draw(drive.origin(),"traffic-go");
        traffic.step(island,drive.position(),0,false);
        drive.spawn(adv::pickups[11].p-adv::Point{0,4900},0);
        draw(drive.origin(),"air-ring");
        drive.spawn(adv::pickups[0].p-adv::Point{0,1400},0);
        draw(drive.origin(),"gold-coin");
        drive.spawn({0,-4900},0);
        for(auto [seconds,name]:std::array{std::pair{0,"weather-clear"},std::pair{68,"weather-haze"},std::pair{147,"weather-storm"}}){
            scenery_tick=seconds*adv::hz;
            front.advance(scenery_tick,drive.position(),drive.heading());
            draw(drive.origin(),name);
        }
        front={};scenery_tick=0;
        drive.spawn({0,adv::river_south-1500},0);
        const auto down=draw(drive.origin(),"river-down",1.);
        if(draw(drive.origin(),"river-up",0.)==down)throw std::runtime_error("drawbridge did not move on screen");
        race_camera.view=RaceCamera::chase;
        drive.spawn(island.sites[adv::garage],adv::garage_heading);draw(drive.origin(),"garage");
        for(const auto& [uv,name]:std::array{
                std::pair{adv::Point{160,805},"quay-junction"},std::pair{adv::Point{876,715},"orchard-junction"},
                std::pair{adv::Point{565,215},"pass-junction"},std::pair{adv::Point{644,648},"arena-junction"}}){
            drive.spawn(adv::from_atlas(uv),0);
            draw(drive.origin(),name);
            controls.pitch=-1.3f;controls.yaw=0;controls.distance=renderer.normalized_distance(9750.f);
            renderer.render();renderer.screenshot(output/(std::string(name)+"-above.png"));
        }
        for(unsigned i:{1u,2u,4u}){
            const auto& shop=adv::vendors[i];
            drive.spawn(shop.bay+adv::Point{-7200,0},49152);
            draw(drive.origin(),shop.name);
        }
        for(const auto& [index,name]:std::array<std::pair<unsigned,const char*>,7>{{
                {0,"harbor"},{15,"vale"},{4,"wood"},{6,"whitecap"},{8,"reservoir"},{12,"ember"},{11,"kasumi"}}}){
            const auto pose=island.on_circuit(index,island.circuits[index].length*.2);
            drive.spawn(pose.p,pose.yaw,int(pose.y));draw(drive.origin(),name);
        }
        for(unsigned i=0;i<island.arenas.size();++i){
            drive.spawn(island.arenas[i].entry,i==3?49152:16384);
            draw(drive.origin(),("arena-"+std::to_string(i)).c_str());
        }
        overlook({635,420},{664,362},"lake-shore");
        overlook({1034,557},{1031,539},"ravine-bridge");
        overlook({584,207},{522,180},"whitecap-pass");
        position(adv::tunnel,0);draw(drive.origin(),"tunnel");
        approach({854,290},adv::ember_view,"ember-foothills");
        approach({963,261},adv::ember_view,"ember-red-rock");
        approach({1062,265},adv::ember_view,"ember-cut");
        approach({1152,245},adv::ember_view,"ember-basalt");
        approach({1239,228},adv::ember_view,"ember-caldera");
        approach({1082,514},adv::falls_view,"east-bank");
        approach({1057,531},adv::falls_view,"east-bend");
        approach({1001,579},adv::falls_view,"river-spur");
        approach({1009,570},adv::falls_view,"river-bend");
        approach({1015,572},adv::falls_view,"falls-approach");
        approach({1026,573},adv::falls_view,"falls-passing");
    }
    race_camera.view=RaceCamera::chase;
    // Keep the same chase camera but exclude the animated car. On a bank its
    // upper pixels can enter the sample after the tires are seated on the road.
    scenery_only=true;
    const auto spray_pixels=[&](adv::Point uv,const char* label){
        approach(uv,adv::falls_view,label);
        const auto before=renderer.readback_bgra();
        scenery_tick+=21;
        const auto after=draw(drive.origin(),(std::string(label)+"-spray").c_str());
        unsigned pixels=0;
        for(std::size_t i=0;i<960*210*4;i+=4)
            if(difference(before,after,i)>16)++pixels;
        std::cout<<label<<": "<<pixels<<" moving pixels\n";
        return pixels;
    };
    const auto mouth=spray_pixels({980,599},"river-mouth");
    const auto bank=spray_pixels({995,593},"west-bank");
    const auto reveal=spray_pixels({1020,574},"falls-reveal");
    scenery_only=false;
    if(mouth || bank)
        throw std::runtime_error("Waterfall is visible too early on the river road");
    if(reveal<10)
        throw std::runtime_error("Waterfall is hidden after rounding the spur");
    constexpr std::array names{"gull-point","mirror-lake-bluff","whitecap-saddle","mount-cinder","split-rock-falls"};
    for(unsigned i=adv::harbor_view;i<adv::site_count;++i){
        if(output.empty() && i<adv::ember_view)continue;
        const auto eye=island.sites[i],goal=adv::sightlines[i-adv::harbor_view];
        overlook(adv::to_atlas(eye),adv::to_atlas(goal),names[i-adv::harbor_view]);
        if(i==adv::ember_view || i==adv::falls_view){
            const auto before=renderer.readback_bgra();scenery_tick+=21;
            if(draw(drive.origin(),i==adv::ember_view?"cinder-plume":"falls-spray")==before)
                throw std::runtime_error("Landmark animation is invisible from its marked road");
        }
        if(!output.empty() && (i==adv::pass_view || i==adv::ember_view)){
            const auto nearby=island.nearby(eye,1800);
            const auto it=std::ranges::find_if(nearby,[&](unsigned j){return adv::distance(island.roads[j].a,eye)<1.;});
            if(it==nearby.end())throw std::runtime_error("Missing signed roadside viewpoint");
            const auto& road=island.roads[*it];
            const auto shoulder=road.side_a*(road.width+440.);
            const auto view=eye+shoulder+adv::Point{-shoulder.z,shoulder.x}*.25;
            overlook(adv::to_atlas(eye),adv::to_atlas(view),i==adv::pass_view?"whitecap-snowman":"ember-cactus");
        }
    }
    {
        const auto home=island.sites[adv::garage];
        IslandScenery district(island,home,false);
        const auto& scenery=district.contacts();
        // Use a generated roadside post, including its real scenery walls.
        // Compare with the exact same approach on bare terrain, tick for tick.
        std::optional<adv::Point> marker;
        for(const auto& [bucket,cell]:scenery.cells)for(const auto& t:cell.trees){
            if(!t.marker || (marker && adv::distance(t.p,home)>=adv::distance(*marker,home)))continue;
            const auto from=t.p-adv::Point{0,1100};
            if(!island.water(from) && std::abs(island.ground(from)-t.base)<100)marker=t.p;
        }
        if(!marker)throw std::runtime_error("No breakable roadside post");
        adv::Profile stock;
        adv::Drive post(rom,island,stock),reference(rom,island,stock);
        for(int pass=0;pass<2;++pass){
            const auto from=*marker-adv::Point{0,1100};
            post.spawn(from,0);reference.spawn(from,0);
            for(int t=0;t<45 && post.position().z<marker->z+350;++t){
                post.step(0x10,{},nullptr,&scenery);reference.step(0x10);
                if(adv::distance(post.position(),reference.position())>.01 ||
                   post.vehicle().body.word(0x4a)!=reference.vehicle().body.word(0x4a))
                    throw std::runtime_error("Roadside post changed travel or speed");
            }
            if(post.position().z<marker->z+350 || !post.fallen().contains(adv::tree_key(*marker)))
                throw std::runtime_error("Failed to drive through a rendered post");
        }
        // Compress the suspension into the public road, away from any imported course.
        drive.spawn(home,adv::garage_heading);
        const auto& vehicle=drive.vehicle();
        auto parked=vehicle_pose(rom,vehicle,vehicle,true,1,0);
        district.localize(parked,drive.origin());
        const auto translate=[&](float dy){
            parked.position[1]+=dy;
            for(auto& sprite:parked.sprites)sprite.position[1]+=dy;
        };
        translate(45.f);
        district.seat(std::span(&parked,1));
        if(parked.road_lift<=0)throw std::runtime_error("Public road did not lift the tires");
        const auto lift=parked.road_lift;
        district.seat(std::span(&parked,1));
        if(std::abs(parked.road_lift-lift)>.01f)throw std::runtime_error("Tires did not settle on the road mesh");
        translate(-500.f);
        const auto jumping=parked.position;
        district.seat(std::span(&parked,1));
        if(parked.position!=jumping)throw std::runtime_error("Jump snapped onto public road");
        const auto dealer=adv::vendors.front().building();
        drive.spawn(dealer-adv::Point{0,1800},0);
        for(int k=0;k<65;++k){
            drive.step(0x10,{},nullptr,&scenery);
            if(drive.position().z>dealer.z-505 || drive.recovered)throw std::runtime_error("Drove inside Harbor Motors");
        }
        if(drive.position().z<dealer.z-900)throw std::runtime_error("Did not reach dealership wall");
        for(unsigned id=0;id<adv::homes.size();++id){
            const auto& house=adv::homes[id];
            IslandScenery street(island,house.exit,false);
            drive.spawn(house.at(0,1080),house.facing()>0?32768:0);
            bool entered=false;
            for(int k=0;k<60;++k){
                drive.step(0x10,{},nullptr,&street.contacts());
                if(adv::home_at(drive.position())==id)entered=true;
                if((drive.position().z-house.bay().z)*house.facing() < -570)throw std::runtime_error("Crossed garage back wall");
            }
            if(!entered){
                auto offset=drive.position()-house.bay();
                std::cerr<<house.name<<" approach ended at "<<offset.x<<" "<<offset.z<<"\n";
                throw std::runtime_error("Garage door blocked");
            }
        }
        std::optional<adv::Point> tree;
        for(const auto& [bucket,cell]:scenery.cells)for(const auto& t:cell.trees){
            if(adv::distance(home,t.p)>23000 || t.height<770 || (tree && adv::distance(*tree,home)<adv::distance(t.p,home)))continue;
            const auto start=t.p-adv::Point{0,1800};
            if(!island.water(start) && std::abs(island.ground(start)-t.base)<130)tree=t.p;
        }
        if(!tree)throw std::runtime_error("No roadside trees near the garage");
        const auto start=*tree-adv::Point{0,1800};
        const auto side=*tree+adv::Point{-2750,460};
        drive.spawn(side,49152);
        race_camera.view=RaceCamera::chase;
        const auto standing=draw(drive.origin(),"tree-standing");
        drive.spawn(start,0);
        for(int k=0;k<75 && !drive.fallen().contains(adv::tree_key(*tree));++k)drive.step(0x10,{},nullptr,&scenery);
        if(!drive.fallen().contains(adv::tree_key(*tree)))throw std::runtime_error("Missed a rendered tree");
        drive.spawn(start,0);
        for(unsigned i=0;i<adv::hz/2;++i)drive.step(0);
        drive.spawn(side,49152);
        const auto fallen=draw(drive.origin(),"tree-fallen");
        if(standing==fallen)throw std::runtime_error("Rebuilt scenery restored a fallen tree");
    }
    {
        IslandBoard board;
        drive.spawn(island.sites[adv::garage],adv::garage_heading);
        const auto gps=board.gps(session,drive,adv::site_count,{});
        unsigned route=0;
        for(unsigned y=0;y<128;++y)for(unsigned x=0;x<208;++x){
            const auto pixel=gps[y*208+x];
            if((x>=160 || y>=120) && pixel)throw std::runtime_error("GPS obscures the playfield");
            if(y<87 && pixel==0xff53bcff)++route;
        }
        if(route<60 || gps[74*208+78]!=0xffb6d370)throw std::runtime_error("Missing GPS route or player arrow");
        adv::Profile cleared;
        cleared.circuit_best.fill(100);cleared.best.fill(100);
        adv::Session roaming{island,cleared,{},0,0,{}};
        if(roaming.waypoint!=adv::no_destination || destination_title(roaming,roaming.waypoint)!=L"Free drive")
            throw std::runtime_error("fully cleared profile has a stale GPS destination");
        board.gps(roaming,drive,roaming.waypoint,{});
        board.map(roaming,drive,roaming.waypoint);
        if(board.guidance.length)throw std::runtime_error("GPS route left after final race");
        adv::Session race{island,{},std::nullopt,0,0,{}};
        drive.spawn(island.circuits[0].parking(),0);
        if(!race.enter_circuit(0,drive))throw std::runtime_error("Rival GPS fixture did not start");
        const auto check_field=[&](const wchar_t* status){
            const auto map=board.gps(race,drive,adv::site_count,status);
            for(auto color:{0xff605effu,0xffffc959u,0xffff8ad7u})
                if(std::ranges::count(map,color)<20)throw std::runtime_error("Missing GPS rival");
            if(map[57*208+78]!=0xffb6d370)throw std::runtime_error("Rival obscured player arrow");
            return std::ranges::find(map,0xff605effu)-map.begin();
        };
        const auto grid=check_field(L"Grid");
        for(unsigned t=0;t<10*adv::hz;++t)race.advance_race(drive,drive.position());
        if(check_field(L"Racing")==grid)throw std::runtime_error("GPS rival never moved");
        const auto start=island.on_circuit(0,0.);
        drive.spawn(start.p,start.yaw,int(start.y));
        auto& field=*race.race;
        const auto& easy=island.circuits[0];
        field.rival_progress={15000.,21000.,0.};
        field.rivals[2].lane=0;field.rivals[2].speed=325.;
        for(unsigned t=0;t<24;++t){
            const auto prior=drive.position();
            drive.step(t<14?0x410:0x10,0,&easy);
            field.advance_gates(island,prior,drive.position(),int(easy.datum));
            field.rival_progress[2]=field.progress+1150.;
            race.draft(drive);
        }
        if(!drive.drafting())throw std::runtime_error("no slipstream on starting straight");
        const auto wake=board.gps(race,drive,adv::site_count,L"Race time   0:02");
        if(wake[8*208+110]!=0xffb6d370)throw std::runtime_error("drafting boost meter did not light");
        if(!output.empty()){
            session.race=field;
            draw(drive.origin(),"easy-ride-wake");
            board.event_hud(renderer,session,{},0,drive.ticks(),0,true);
            renderer.set_bonus_overlay(board.gps(session,drive,adv::site_count,L"Race time   0:02"),15,1,0,{});
            renderer.render();renderer.screenshot(output/"easy-ride-draft.png");
            session.race.reset();renderer.clear_bonus_overlay();renderer.pause_panel.clear();
        }
    }
    {
        const auto saved=session.profile;
        session.profile={};session.profile.xp=3900;
        IslandBoard board;
        race_camera.view=RaceCamera::chase;
        for(auto e:{adv::ferry_dash,adv::train_dash,adv::jet_dash}){
            const auto& course=adv::challenge(e);
            const auto label=adv::event_names[e];
            if(!output.empty()){
                drive.spawn(course.start,0);
                board.event_hud(renderer,session,adv::ferry+unsigned(e),1.,0,0);
                draw(drive.origin(),(std::string(label)+"-briefing").c_str());
            }
            if(!session.start(e))throw std::runtime_error(label);
            session.reset(drive);
            IslandScenery scenery(island,drive.origin(),false);
            while(session.countdown())session.tick(drive.position(),&drive);
            for(unsigned t=0;t<course.duration && !session.pursuit_finished();++t){
                drive.step(0x410,0,nullptr,&scenery.contacts());
                session.tick(drive.position(),&drive);
                if(!output.empty() && t==(e==adv::ferry_dash?course.duration/2:6)){
                    board.event_hud(renderer,session,{},0,t,0);
                    draw(drive.origin(),label,drive.bridge_position());
                }
            }
            if(!session.pursuit_finished() || !session.pursuit->won)throw std::runtime_error(label);
            if(!output.empty()){
                for(unsigned t=0;t<adv::hz*2;++t){
                    drive.step(std::int16_t(drive.vehicle().body.word(0x4a))>32?0x40:0,0,nullptr,&scenery.contacts());
                    session.tick(drive.position(),&drive);
                }
                board.event_hud(renderer,session,{},0,0,0);
                draw(drive.origin(),(std::string(label)+"-win").c_str(),drive.bridge_position());
            }
            session.cancel();renderer.pause_panel.clear();
        }
        session.profile=saved;
    }
    if(!output.empty()){
        drive.spawn(island.sites[adv::garage],adv::garage_heading);
        IslandBoard board;
        board.quality(renderer.modern_ui());
        race_camera.view=RaceCamera::chase;
        draw(drive.origin(),"gps-start");
        renderer.set_bonus_overlay(board.gps(session,drive,adv::site_count,L"Enter / RB  Garage"),15,1,0,{});
        renderer.render();renderer.screenshot(output/"gps-garage.png");
        renderer.clear_bonus_overlay();
        position(adv::quay,12000);
        draw(drive.origin(),"gps-road");
        renderer.set_bonus_overlay(board.gps(session,drive,adv::site_count,{}),15,1,0,{});
        renderer.render();renderer.screenshot(output/"gps-harbor.png");
        renderer.clear_bonus_overlay();
        drive.spawn(island.sites[adv::garage],adv::garage_heading);
        renderer.render_course_map(board.map(session,drive,adv::lake_view));

        renderer.screenshot(output/"island-map.png");
        renderer.render_course_map(board.map(session,drive,challenge_destination+4));
        renderer.screenshot(output/"skills-map.png");
        renderer.render_course_map(board.map(session,drive,adv::site_count,{.local=true}));
        renderer.screenshot(output/"harbor-road-map.png");
    }
    return 0;
} catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
