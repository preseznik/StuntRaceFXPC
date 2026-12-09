#include "srf/watercraft.hpp"
#include <algorithm>
#include <cmath>
#include <iostream>
#include <stdexcept>

namespace {
using namespace srf::watercraft;
void require(bool ok,const char* message){if(!ok)throw std::runtime_error(message);}

void check_surface() {
    constexpr float x=-140,z=194,t=8.5f;
    const auto sample=surface(x,z,t);
    const auto next=surface(x,z,t+.01f);
    require(std::abs((next.height-sample.height)/.01f-sample.vertical_speed)<.04f,"Wave surface and vertical velocity disagree");
    require(std::abs(surface(x,z,t+.6f).height-sample.height)>.08f,"The offshore swell did not move");
    require(land_height(0,0)>40 && land_height(300,0)<0,"The course must have both high ground and open water");

    WaveField waves;
    waves.activate({250,0,-203},1);
    require(std::ranges::all_of(waves.starts(),[](unsigned tick){return tick==0;}),"A swell formed in the starting bay");
    waves.activate({-310,0,-82},Run::rate*4);
    waves.activate({-306,0,-11},Run::rate*5);
    require(waves.starts()[0]==Run::rate*4 && waves.starts()[1]==0,"An approaching rider must start just the local swell set");
    float crest=0;
    for(unsigned tick=Run::rate*5;tick<Run::rate*15;++tick) {
        const auto wave=waves.sample(-306,-11,float(tick)/Run::rate);
        crest=std::max(crest,wave.swell);
    }
    require(crest>1.8f && waves.sample(250,-203,12).swell==0,"Active crests must build in the chosen stretch");
    const auto at=waves.sample(-306,-11,7);
    require(std::abs((waves.sample(-306,-11,7.001f).height-at.height)*1000-at.vertical_speed)<.03f,
        "Swell motion must match the vertical speed seen by the hull");
}

void check_chase() {
    ChaseCamera idle,fast;
    Ski still{},moving{};
    moving.velocity.z=25;
    idle.update(still,0,0);fast.update(moving,0,0);
    for(unsigned frame=1;frame<=60;++frame) {
        still.yaw=moving.yaw=.42f*frame/60;
        idle.update(still,0,1.f/60);
        fast.update(moving,0,1.f/60);
    }
    require(idle.update(still,0,0).yaw<.24f && fast.update(moving,0,0).yaw>.34f,"Camera follow needs more lag at idle than at speed");
    for(unsigned frame=0;frame<240;++frame)idle.update(still,0,1.f/60);
    require(idle.update(still,0,0).yaw>.41f,"The idle camera did not settle behind the ski");
    idle.reset();still.yaw=3.13f;idle.update(still,0,0);
    still.yaw=-3.13f;
    require(std::abs(idle.update(still,0,.1f).yaw)>3,"The camera took the long way across the yaw wrap");
}

void check_jump_camera() {
    constexpr float base=ChaseCamera::driving_pitch,dt=1.f/60;
    const auto ride=[](float peak,float duration) {
        ChaseCamera camera;
        Ski ski{};
        camera.update(ski,0,0);
        ski.on_water=false;
        ski.pitch=.55f;
        float rise_lag=0,fall_lag=0,tilt=0;
        for(unsigned frame=1;frame<=unsigned(60*duration);++frame) {
            const auto time=frame*dt/duration;
            ski.position.y=4*peak*time*(1-time);
            ski.velocity.y=4*peak*(1-2*time)/duration;
            const auto pose=camera.update(ski,0,dt);
            const auto error=ski.position.y-pose.height;
            rise_lag=std::max(rise_lag,error);
            fall_lag=std::max(fall_lag,-error);
            tilt=std::max(tilt,pose.pitch-base);
        }
        require(rise_lag>.15f && fall_lag>.1f && rise_lag<1.701f && fall_lag<1.351f,
            "The ski must move ahead of the vertical camera on both ascent and descent");
        ski.on_water=true;ski.position.y=0;ski.pitch=0;ski.velocity.y=0;
        for(unsigned frame=0;frame<60;++frame)camera.update(ski,0,dt);
        const auto settled=camera.update(ski,0,0);
        require(std::abs(settled.pitch-base)<.002f && std::abs(settled.height)<.01f,
            "The camera must return gently to racing view after landing");
        ski.position.y=3;camera.reset();
        const auto crest=camera.update(ski,3,dt);
        require(crest.height==3 && crest.pitch==base,"A reset or tall water crest should not trigger an aerial tilt");
        return tilt;
    };
    const auto hop=ride(1.05f,.9f),jump=ride(5.2f,1.5f);
    require(hop<.002f && jump>.075f && jump<.131f,"Pitch lift should be reserved for larger jumps and kept within a useful angle");
}

void check_tricks() {
    const Course course;
    for(auto model:{Model::skimmer,Model::switchback}) {
        Run jumping(course,model);
        for(unsigned tick=0;tick<Run::rate*35;++tick) {
            const auto& ski=jumping.ski();
            const auto& ramp=Course::ramps[0];
            if(jumping.next_gate()==ramp.gate && !ski.on_ramp && !ski.on_water &&
               ramp.local(ski.position).z>ramp.length+5.f)break;
            jumping.step(reference_input(course,jumping,true));
        }
        require(jumping.next_gate()==3 && !jumping.ski().on_water && !jumping.ski().on_ramp,
            "The trick test did not reach a boat jump");
        const auto flick=[](Run& run,float steer,float trim,unsigned ticks) {
            for(unsigned i=0;i<ticks;++i)run.step({steer,1,false,false,trim});
        };
        auto late=jumping;
        flick(late,0,-1,1);flick(late,0,0,44);flick(late,0,1,1);
        require(late.trick_pose().kind==Trick::none,"A stale lean triggered a trick");
        Run floating(course,model);
        for(unsigned i=0;i<Run::countdown_ticks;++i)floating.step({});
        floating.step({0,0,false,false,-1});floating.step({0,0,false,false,1});
        require(floating.trick_pose().kind==Trick::none,"A waterborne reversal triggered a trick");
        for(auto kind:{Trick::backflip,Trick::roll_left,Trick::roll_right,Trick::dive}) {
            auto rider=jumping;
            const auto horizontal=kind==Trick::roll_left || kind==Trick::roll_right;
            const auto first=kind==Trick::dive || kind==Trick::roll_left?1.f:-1.f;
            flick(rider,horizontal?first:0,horizontal?0:first,3);
            flick(rider,0,0,4);
            flick(rider,horizontal?-first:0,horizontal?0:-first,3);
            require(rider.trick_pose().kind==kind,"A quick jump gesture selected the wrong trick");
            unsigned submerged_ticks=0;
            float rotation=0,depth=0,crouch=0;
            for(unsigned i=0;i<Run::rate*4;++i) {
                rider.step(reference_input(course,rider,true));
                const auto& ski=rider.ski();
                const auto pose=rider.trick_pose();
                if(kind==Trick::backflip)rotation=std::max(rotation,pose.pitch);
                if(horizontal)rotation=std::max(rotation,kind==Trick::roll_left?pose.roll:-pose.roll);
                submerged_ticks+=ski.submerged;
                crouch=std::max(crouch,pose.crouch);
                depth=std::max(depth,rider.water().sample(ski.position.x,ski.position.z,rider.seconds()).height-ski.position.y);
            }
            require(rider.recoveries()==0 && rider.trick_pose().kind==Trick::none && !rider.ski().submerged,
                "The stunt did not return to riding cleanly");
            if(kind==Trick::dive)
                require(submerged_ticks>=75 && submerged_ticks<=95 && crouch>.98f && depth>1.65f,
                    "The dive needs a crouch and a bounded interval below the surface");
            else require(rotation>6 && submerged_ticks==0,"The aerial trick did not finish its full rotation");
        }
    }
}

void check_chains_and_wipeouts() {
    const Course course;
    Run launch(course);
    const auto& ramp=Course::ramps[2];
    for(unsigned tick=0;tick<Run::rate*110;++tick) {
        const auto& ski=launch.ski();
        if(launch.next_gate()==Course::arch_gate && !ski.on_ramp && !ski.on_water &&
            ramp.local(ski.position).z>ramp.length+1)break;
        launch.step(reference_input(course,launch));
    }
    require(launch.next_gate()==Course::arch_gate && launch.ski().position.y>4.f,"Rider missed the arch ramp");
    const auto& gate=course.gates[Course::arch_gate];
    const auto front=gate.center-gate.direction*5.f,back=gate.center+gate.direction*5.f;
    const Vec drop{0,gate.center.y,0};
    require(crosses_gate(gate,front,back) && !crosses_gate(gate,front-drop,back-drop),
        "The arch checkpoint must require the elevated opening");

    auto single=launch,combo=launch;
    for(auto* run:{&single,&combo}) {
        run->step({0,1,false,false,-1});run->step({0,1,false,false,1});
    }
    combo.step({-1,1});combo.step({1,1});
    for(unsigned i=0;i<Run::rate*4 && (!single.score() || !combo.score());++i) {
        if(!single.score())single.step({0,1});
        if(!combo.score())combo.step({0,1});
    }
    require(single.score()>0 && single.last_chain()==1 && combo.score()>single.score() && combo.last_chain()==2,
        "A landed flip and roll must score as a two-trick combo");

    auto crash=launch;
    for(unsigned i=0;i<Run::rate/5;++i)crash.step({0,1});
    crash.step({0,1,false,false,-1});
    float rotation=0;
    for(unsigned i=0;i<Run::rate*4 && !crash.swim_ticks();++i) {
        crash.step({0,1,false,false,1});
        rotation=std::max(rotation,crash.trick_pose().pitch);
    }
    require(rotation>12.57f && crash.swim_ticks()==1 && crash.wipeouts()==1 && crash.score()==0,
        "Holding a trick must continue past two rotations and a bad landing must drop its score");
    auto roll=launch;
    roll.step({1,1});
    rotation=0;
    for(unsigned i=0;i<Run::rate*4 && !roll.swim_ticks() && !roll.score();++i) {
        roll.step({-1,1});
        rotation=std::max(rotation,std::abs(roll.trick_pose().roll));
        if(i==Run::rate/2)require(rotation>1.5f && rotation<3.6f,"A roll should take about a second to turn over");
    }
    require(rotation>12.57f,"A held barrel roll stopped after one revolution");
    require(srf::flight::length(crash.swimmer()-crash.ski().position)>3.f,"The rider did not separate from the ski");
    auto timeout=crash;
    const auto checkpoint=crash.next_gate();
    for(unsigned i=1;i<Run::swim_limit;++i)timeout.step({});
    require(timeout.swim_ticks()==Run::swim_limit,"Automatic respawn occurred before ten seconds");
    timeout.step({});
    require(!timeout.swim_ticks() && timeout.next_gate()==checkpoint,"Automatic respawn lost the current checkpoint");
    for(unsigned i=0;i<Run::rate*5 && crash.swim_ticks();++i)crash.step(reference_input(course,crash));
    require(!crash.swim_ticks() && crash.ski().position!=timeout.ski().position && crash.next_gate()==checkpoint,
        "Swimming back to the ski must remount it in place");
}

void check_run() {
    const Course course;
    const auto& gate=course.gates[0];
    const auto a=gate.center-gate.direction*4,b=gate.center+gate.direction*4;
    const Vec beside{gate.direction.z*gate.half_width,0,-gate.direction.x*gate.half_width};
    require(crosses_gate(gate,a,b) && !crosses_gate(gate,b,a) && !crosses_gate(gate,a+beside,b+beside),
        "A buoy pair must count only a forward pass between its markers");
    Run run(course),repeat(course);
    const auto& start_line=course.start_finish();
    require(!run.started() && srf::flight::dot(run.ski().position-start_line.center,start_line.direction)<0,
        "The rider must start behind the same buoys used to finish");
    unsigned airborne=0;
    float peak=0;
    for(unsigned tick=0;tick<Run::rate*140 && !run.finished();++tick) {
        const auto input=reference_input(course,run);
        const auto before=run.ski().position;
        const auto started=run.started();
        run.step(input);repeat.step(input);
        const auto& ski=run.ski();
        require(ski.position==repeat.ski().position && ski.velocity==repeat.ski().velocity &&
            run.next_gate()==repeat.next_gate(),"The wave and race replay diverged");
        if((!started && run.started()) || run.finished())
            require(crosses_gate(start_line,before,ski.position),"The start and finish did not use the same crossing");
        airborne+=!ski.on_water;
        peak=std::max(peak,std::hypot(ski.velocity.x,ski.velocity.z));
        if(run.recoveries()) {
            std::cerr<<"Recovery at gate "<<run.next_gate()+1<<", tick "<<tick<<'\n';
            throw std::runtime_error("The reference line grounded the ski");
        }
    }
    require(run.started() && run.finished() && run.time_ticks()==repeat.time_ticks(),"The reference ski missed a buoy pair");
    require(airborne>0 && peak>20,"The ski never planed and left the water across the swells");
    std::cout<<"Coral Wake: "<<double(run.time_ticks())/Run::rate<<" seconds, "<<airborne<<" airborne ticks, "<<peak*3.6f<<" km/h peak\n";
    run.restart();
    require(run.next_gate()==0 && run.countdown()==Run::countdown_ticks,"Restart did not restore the time trial");
}

void check_pivot_and_trim() {
    const Course course;
    for(auto model:{Model::skimmer,Model::switchback}) {
        Run raised(course,model),lowered(course,model);
        for(unsigned tick=0;tick<Run::countdown_ticks;++tick){raised.step({});lowered.step({});}
        const auto start=raised.ski();
        for(unsigned tick=0;tick<Run::rate;++tick) {
            raised.step({1,0,false,false,1});
            lowered.step({1,0,false,false,-1});
        }
        const auto& up=raised.ski();const auto& down=lowered.ski();
        require(std::abs(up.yaw-start.yaw)>.25f && std::abs(up.yaw-start.yaw)<.6f,"Idle rotation should be slow");
        require(up.position.x==start.position.x && up.position.z==start.position.z,"Idle rotation displaced the ski");
        require(up.pitch-down.pitch>.36f,"Rider weight has no effect on hull pitch");

        raised.restart();lowered.restart();
        const auto clearance=[](const Run& run){
            const auto& p=run.ski().position;
            return p.y-run.water().sample(p.x,p.z,run.seconds()).height;
        };
        float high=0,low=0;
        for(unsigned tick=0;tick<Run::rate*18;++tick) {
            auto a=reference_input(course,raised),b=reference_input(course,lowered);
            a.trim=1;b.trim=-1;
            raised.step(a);lowered.step(b);
            high=std::max(high,clearance(raised));low=std::max(low,clearance(lowered));
        }
        std::cout<<"Jump clearance: "<<high<<" m leaning back, "<<low<<" m leaning forward\n";
        require(high>low+.18f,"Leaning into the crest should change jump height");
    }
}

void check_punches() {
    const Course course;
    constexpr std::array models{Model::switchback,Model::skimmer};
    for(int side:{-1,1}) {
        unsigned hits=0;
        for(unsigned attempt=0;attempt<32;++attempt) {
            Grid grid(course,models);
            for(unsigned tick=0;tick<Run::countdown_ticks+attempt;++tick)grid.step(std::array<Input,2>{});
            auto replica=grid,wrong_side=grid;
            const auto place=[](Grid& match,float offset) {
                for(unsigned seat=0;seat<2;++seat) {
                    const float x=-340.f+seat*offset,z=-620.f;
                    const float y=match.water().sample(x,z,match.seconds()).height+.16f;
                    const_cast<Ski&>(match.pilots()[seat].ski())={{x,y,z},{},0};
                }
            };
            std::array<Input,2> input{};input[0].side_action=side;
            place(grid,side*1.6f);place(replica,side*1.6f);place(wrong_side,side*-1.6f);
            float reach=0;
            for(unsigned tick=0;tick<Run::rate;++tick) {
                grid.step(input);replica.step(input);wrong_side.step(input);
                require(grid.digest()==replica.digest(),"Punch outcomes must replay deterministically");
                reach=std::max(reach,grid.pilots()[0].punch_pose()*side);
            }
            hits+=grid.pilots()[1].wipeouts();
            require(reach>.9f && grid.pilots()[0].punch_pose()==0 && wrong_side.pilots()[1].wipeouts()==0,
                "A held punch must animate once on its selected side");
        }
        require(hits>0 && hits<32,"A punch in range should sometimes wipe out the adjacent rider");
    }
}

void check_grid() {
    const Course course;
    constexpr std::array models{Model::switchback,Model::skimmer,Model::switchback,Model::skimmer};
    for(unsigned size:{2u,3u,4u}) {
        Grid race(course,std::span(models).first(size)),replica(course,std::span(models).first(size));
        std::array<unsigned,Grid::capacity> airborne{},line_crossings{},previous_gate{};
        std::array<Vec,Grid::capacity> previous_pos{};
        while(!race.finished()) {
            std::array<Input,Grid::capacity> inputs{};
            for(unsigned i=0;i<size;++i) {
                inputs[i]=bot_input(course,race.pilots()[i],i,&race.water());
                airborne[i]+=!race.pilots()[i].ski().on_water;
                previous_gate[i]=race.pilots()[i].next_gate();
                previous_pos[i]=race.pilots()[i].ski().position;
            }
            race.step(inputs);replica.step(inputs);
            require(race.digest()==replica.digest(),"Grid state diverged on identical inputs");
            for(unsigned i=0;i<size;++i) {
                const auto& rider=race.pilots()[i];
                if(previous_gate[i]!=Course::finish_gate || rider.next_gate()==Course::finish_gate)continue;
                require(crosses_gate(course.start_finish(),previous_pos[i],rider.ski().position),
                    "A lap counted away from the finish buoys");
                ++line_crossings[i];
            }
        }
        for(unsigned i=0;i<size;++i) {
            const auto& rider=race.pilots()[i];
            std::cout<<size<<" seats, rider "<<i<<": "<<rider.next_gate()<<" gates, "<<
                rider.recoveries()<<" recoveries, "<<airborne[i]<<" airborne ticks\n";
            require(rider.finished() && line_crossings[i]==Course::race_laps && rider.recoveries()==0 && rider.wipeouts()==0 &&
                airborne[i]>0,"A bot failed to clear all laps cleanly");
        }
        require(race.position(race.winner())==1,"Race winner placement failed");
    }
}

void check_routes() {
    const Course course;
    for(auto model:{Model::skimmer,Model::switchback}) {
        Run shortcut(course,model),safe(course,model);
        std::array<unsigned,Course::gate_count+1> fast_time{},safe_time{};
        std::array<bool,2> ramps{},airborne{};
        unsigned dolphin_legs=0;
        float highest_breach=0,flip=0;
        for(unsigned tick=0;tick<Run::rate*150 && (!shortcut.finished() || !safe.finished());++tick) {
            const auto follow=[&](Run& run,bool fast,auto& times) {
                if(run.finished())return;
                const auto before=run.next_gate();
                run.step(reference_input(course,run,fast));
                if(before!=run.next_gate())times[run.next_gate()]=run.time_ticks();
            };
            follow(shortcut,true,fast_time);follow(safe,false,safe_time);
            for(unsigned i=0;i<ramps.size();++i) {
                const auto& ramp=Course::ramps[i];
                if(shortcut.next_gate()!=ramp.gate)continue;
                const auto p=ramp.local(shortcut.ski().position);
                ramps[i]|=shortcut.ski().on_ramp;
                if(ramps[i] && std::abs(p.x)<ramp.width*.5f && std::abs(p.z-ramp.length-11)<.8f) {
                    const auto terrain=i==0?2.55f:land_height(shortcut.ski().position.x,shortcut.ski().position.z);
                    airborne[i]|=!shortcut.ski().on_water && !shortcut.ski().on_ramp && shortcut.ski().position.y>terrain+.6f;
                }
            }
            if(const auto dolphin=dolphin_pose(course,safe,safe.water(),safe.seconds())) {
                dolphin_legs|=1u<<safe.dolphin().gate;
                const auto p=dolphin->position;
                highest_breach=std::max(highest_breach,p.y-safe.water().sample(p.x,p.z,safe.seconds()).height);
                flip=std::max(flip,dolphin->pitch);
            }
            if(shortcut.recoveries() || safe.recoveries()) {
                const auto& fail=shortcut.recoveries()?shortcut:safe;
                std::cerr<<(shortcut.recoveries()?"Shortcut":"Bypass")<<" needed a reset at gate "<<fail.next_gate()+1<<'\n';
                throw std::runtime_error("A route needed a reset");
            }
        }
        require(shortcut.finished() && safe.finished(),"Both lines must clear every buoy gate");
        for(unsigned i=0;i<ramps.size();++i) {
            const auto gate=Course::ramps[i].gate;
            const auto fast=fast_time[gate+1]-fast_time[gate],slow=safe_time[gate+1]-safe_time[gate];
            std::cout<<"Ramp "<<i+1<<": "<<ramps[i]<<" rode, "<<airborne[i]<<" cleared, "<<float(fast)/Run::rate
                     <<" seconds versus "<<float(slow)/Run::rate<<" around\n";
            require(ramps[i] && airborne[i] && fast<slow,"A shortcut did not launch cleanly or save time");
        }
        require(dolphin_legs==((1u<<1)|(1u<<7)|(1u<<12)) && highest_breach>2.4f && flip>6,
            "The dolphin must join, breach, flip and dive in its three encounters");
    }
}

void check_continuous_trial() {
    const Course course;
    constexpr std::array models{Model::skimmer};
    Grid trial(course,models);
    const auto& run=trial.pilots().front();
    std::uint64_t first=0;
    unsigned gesture=0,first_score=0;
    for(unsigned tick=0;tick<Run::rate*250 && run.lap()<3;++tick) {
        const auto previous=run.lap();
        auto input=bot_input(course,run,0,&trial.water());
        if(run.started() && (gesture || run.ski().on_water) && gesture<Run::rate/2) {
            input.tricks=true;
            input.trim=gesture++==0?1.f:-1.f;
        }
        trial.step(std::array{input});
        if(run.lap()==previous)continue;
        require(run.next_gate()==0 && run.lap_score()==0 && run.lap_timer().elapsed(run.time_ticks())==0 &&
                run.lap_timer().last()>0 && !run.finished() && !trial.finished(),
                "The time trial must restart its lap clock at the shared line");
        if(run.lap()==2) {
            first=run.lap_timer().last();
            first_score=run.last_lap_score();
        }
    }
    require(run.lap()==3 && run.lap_timer().best()==std::min(first,run.lap_timer().last()) &&
            run.recoveries()==0 && !trial.finished(),"The ski must complete two laps and remain in play");
    require(first_score>0 && run.last_lap_score()==0 && run.best_lap_score()==first_score,
            "Lap scores must reset at the line while retaining the best completed score");
    trial.restart();
    require(run.lap()==1 && !run.lap_timer().completed() && !run.best_lap_score(),"Restart carried over time trial records");
}

void check_landings_and_handstands() {
    const Course course;
    Run rider(course);
    for(unsigned i=0;i<Run::countdown_ticks;++i)rider.step({});
    // Set up narrowly targeted physics cases without depending on the wave at the end of a full replay.
    const auto pose=[](Run& run)->Ski&{return const_cast<Ski&>(run.ski());};
    auto missed=rider;
    const auto& start_gate=course.start_finish();
    const auto forward=start_gate.direction;
    const Vec gate_side{forward.z,0,-forward.x};
    const auto gate_yaw=std::atan2(forward.x,forward.z);
    const auto crossing=[&](float offset) {
        auto location=start_gate.center-forward*.04f+gate_side*offset;
        location.y=missed.water().sample(location.x,location.z,missed.seconds()).height+.2f;
        pose(missed)={location,forward*16.f,gate_yaw};
        missed.step({});
    };
    crossing(24.f);
    require(!missed.started() && !missed.missed_checkpoint(),"A nearby missed buoy must not flash yet");
    pose(missed).position=pose(missed).position+forward*61.f;
    require(missed.missed_checkpoint(),"Leaving a buoy pair behind should activate its warning");
    crossing(0);
    require(missed.started() && !missed.missed_checkpoint(),"Going through the buoy pair should clear the warning");
    const auto& ramp=Course::ramps.front();
    const auto middle=ramp.approach+ramp.direction*7.f;
    const auto level=rider.water().sample(ramp.approach.x,ramp.approach.z,rider.seconds()).height;
    require(!ramp.landing(middle+Vec{8,5,8},middle+Vec{8,0,8},level,level),"A ski outside the deck hit the ramp");
    for(float direction:{-1.f,1.f}) {
        auto landing=rider;
        pose(landing)={middle+Vec{0,level+ramp.height(7.f)+.31f,0},
            ramp.direction*(direction*6.f)+Vec{0,-15,0},0,0,0,0,0,false};
        landing.step({});
        require(landing.ski().velocity.y>2 && !landing.ski().on_water && !landing.ski().on_ramp &&
                landing.ski().position.y>level+ramp.height(ramp.local(landing.ski().position).z)+.23f,
                "An airborne landing must rebound above the ramp in either direction");
    }
    const auto begin_handstand=[](Run& run) {
        run.step({0,0,false,false,1});
        run.step({0,0,false,false,-1});
        require(run.handstand_ticks()>0,"Back then forward must start a handstand on water");
    };
    auto balanced=rider;
    begin_handstand(balanced);
    for(unsigned i=0;i<Run::rate/2;++i)balanced.step({0,0,false,false,-1});
    require(balanced.handstand_pose()>.9f && balanced.handstand_points()>0,"A held handstand did not build its pose and score");
    balanced.step({});
    require(balanced.score()>0 && !balanced.swim_ticks(),"Releasing the handstand must bank its points");
    auto held=rider;
    held.step({0,0,true,false,0,true,1});
    held.step({0,1,false,false,0,true,-1});
    require(held.handstand_ticks()>0,"The Down and Up arrows must also start a handstand");
    for(unsigned i=1;i<Run::handstand_warning;++i)held.step({0,0,false,false,0,true,-1});
    require(held.handstand_ticks()==Run::handstand_warning && !held.handstand_wobble() && !held.swim_ticks(),
            "The handstand must stay balanced for four seconds");
    held.step({0,0,false,false,0,true,-1});
    require(held.handstand_wobble()>0 && !held.swim_ticks(),"The fifth second must warn before wiping out");
    auto released=held;
    released.step({});
    require(released.score()>0 && !released.swim_ticks(),"Releasing during the wobble must still bank the trick");
    for(unsigned i=Run::handstand_warning+1;i<Run::handstand_limit-1;++i)held.step({0,0,false,false,0,true,-1});
    require(held.handstand_ticks()==Run::handstand_limit-1 && !held.swim_ticks(),
            "The warning must run for the full final second");
    held.step({0,0,false,false,0,true,-1});
    require(held.swim_ticks()>0 && held.score()==0,"Holding the handstand too long must wipe out and lose its pending points");
    auto ramp_hit=rider;
    begin_handstand(ramp_hit);
    auto& approaching=pose(ramp_hit);
    approaching.position=ramp.approach+ramp.direction*.7f+Vec{0,level+.34f,0};
    approaching.velocity=ramp.direction*15.f;
    approaching.yaw=std::atan2(ramp.direction.x,ramp.direction.z);
    ramp_hit.step({0,1,false,false,-1});
    require(ramp_hit.swim_ticks()>0,"Hitting a ramp upside down must unseat the rider");
    auto crest=rider;
    begin_handstand(crest);
    const auto start=crest.ski().position;
    const auto water=crest.water().sample(start.x,start.z,crest.seconds()).height;
    pose(crest).velocity.y=8.f;
    crest.step({0,0,false,false,-1});
    auto chop=crest;
    pose(chop).position.y=water+Run::handstand_jump_limit-.4f;
    pose(chop).velocity.y=0.f;
    for(unsigned i=0;i<Run::rate/5;++i)chop.step({0,0,false,false,-1});
    require(chop.handstand_ticks()>0 && !chop.swim_ticks(),"Foam and chop must leave the rider balanced");
    pose(crest).position.y=water+Run::handstand_jump_limit+.25f;
    pose(crest).velocity.y=3.f;
    for(unsigned i=0;i<Run::rate/8-2;++i)crest.step({0,0,false,false,-1});
    require(crest.handstand_ticks()>0 && !crest.swim_ticks(),"Brief airborne contact tripped the big-jump rule");
    for(unsigned i=0;i<4 && !crest.swim_ticks();++i)crest.step({0,0,false,false,-1});
    require(crest.swim_ticks()>0,"A sustained high jump upside down must unseat the rider");
    auto steer=rider;
    begin_handstand(steer);
    const auto yaw=steer.ski().yaw;
    for(unsigned i=0;i<Run::rate/3;++i)steer.step({.81f,0,false,false,-.53f});
    require(steer.handstand_ticks()>0 && steer.handstand_lean()>.40f && std::abs(yaw-steer.ski().yaw)>.04f,
            "Gentle turning should lean and steer without ending the handstand");
    for(unsigned i=0;i<Run::rate/8;++i)steer.step({1,0,false,false,-1});
    steer.step({0,0,false,false,-1});
    require(steer.handstand_ticks()>0,"A quick keyboard turn should stay balanced");
    for(unsigned i=0;i<Run::rate/4;++i)steer.step({1,0,false,false,0});
    require(steer.swim_ticks()==1,"A sustained full-lock handstand turn should throw the rider");

    const auto& beach=Course::ramps[1];
    const Vec across{beach.direction.z,0,-beach.direction.x};
    const auto center=beach.approach+beach.direction*(beach.length+11.f)-across*23.f;
    const auto above=[](Vec point,float offset) {point.y=land_height(point.x,point.z)+offset;return point;};
    auto sliding=rider;
    pose(sliding)={above(center+across*22.f,.27f),across*17.f+Vec{0,-16,0},std::atan2(across.x,across.z),0,0,0,0,false};
    sliding.step({});
    require(sliding.ski().on_land && srf::flight::dot(sliding.ski().velocity,across)>12,
            "Landing on shallow sand must keep forward momentum");
    for(unsigned i=0;i<Run::rate*2 && !sliding.ski().on_water;++i)sliding.step({});
    require(sliding.ski().on_water && sliding.recoveries()==0,"The ski must slide off the beach and re-enter the water");
    auto beached=rider;
    pose(beached)={above(center+across*25.f,.24f),{},std::atan2(across.x,across.z),0,0,0,0,false,false,false,true};
    auto still=beached;
    for(unsigned i=0;i<Run::rate*2 && !beached.ski().on_water;++i) {
        beached.step({0,0,false,false,i/18%2==0?1.f:-1.f});
        still.step({0,0,false,false,1.f});
    }
    require(beached.ski().on_water && !beached.recoveries() && !still.ski().on_water,
            "Alternating lean must move a stopped ski off the sand");
    auto stranded=rider;
    pose(stranded)={above(center+beach.direction*9.f,.27f),{0,-16,0},0,0,0,0,0,false};
    stranded.step({});
    require(stranded.stranded_ticks()==Run::stranded_limit && !stranded.recoveries(),
            "A steep landing must strand the ski before resetting it");
    for(unsigned i=0;i<Run::stranded_limit-1;++i)stranded.step({});
    require(stranded.stranded_ticks()==1 && !stranded.recoveries(),"The steep bank reset fired before its delay");
    stranded.step({});
    bool blinked=false;
    for(unsigned i=0;i<Run::rate;++i) {
        blinked|=!stranded.visible();
        stranded.step({});
    }
    require(stranded.recoveries()==1 && blinked,"The reset must return to the checkpoint and blink");
}
}

int main() {
    try {
        check_surface();check_chase();check_jump_camera();check_tricks();check_chains_and_wipeouts();
        check_pivot_and_trim();check_run();check_grid();check_punches();check_routes();check_continuous_trial();check_landings_and_handstands();
        const Course course;
        const std::array models{Model::skimmer,Model::switchback,Model::skimmer,Model::switchback};
        for(const auto speed:{srf::EventSpeed::sport,srf::EventSpeed::pro}) for(unsigned size:{2u,3u,4u}) {
            Grid grid(course,std::span(models).first(size),speed);
            for(unsigned tick=0;tick<Run::rate*300 && !grid.finished();++tick) {
                std::array<Input,4> inputs{};
                for(unsigned seat=0;seat<size;++seat)inputs[seat]=bot_input(course,grid.pilots()[seat],seat,&grid.water());
                grid.step(inputs);
            }
            for(const auto& rider:grid.pilots())require(rider.finished() && rider.lap()==Course::race_laps &&
                rider.recoveries()==0 && rider.wipeouts()==0,"Each watercraft class must clear every lap without recovery");
        }
        return 0;
    }
    catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
}
