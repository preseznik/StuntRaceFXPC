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

void check_run() {
    const Course course;
    const auto& gate=course.gates[0];
    const auto a=gate.center-gate.direction*4,b=gate.center+gate.direction*4;
    const Vec beside{gate.direction.z*gate.half_width,0,-gate.direction.x*gate.half_width};
    require(crosses_gate(gate,a,b) && !crosses_gate(gate,b,a) && !crosses_gate(gate,a+beside,b+beside),
        "A buoy pair must count only a forward pass between its markers");
    Run run(course),repeat(course);
    unsigned airborne=0;
    float peak=0;
    for(unsigned tick=0;tick<Run::rate*140 && !run.finished();++tick) {
        const auto input=reference_input(course,run);
        run.step(input);repeat.step(input);
        const auto& ski=run.ski();
        require(ski.position==repeat.ski().position && ski.velocity==repeat.ski().velocity &&
            run.next_gate()==repeat.next_gate(),"The wave and race replay diverged");
        airborne+=!ski.on_water;
        peak=std::max(peak,std::hypot(ski.velocity.x,ski.velocity.z));
        if(run.recoveries()) {
            std::cerr<<"Recovery at gate "<<run.next_gate()+1<<", tick "<<tick<<'\n';
            throw std::runtime_error("The reference line grounded the ski");
        }
    }
    require(run.finished() && run.time_ticks()==repeat.time_ticks(),"The reference ski missed a buoy pair");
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

void check_grid() {
    const Course course;
    constexpr std::array models{Model::switchback,Model::skimmer,Model::switchback,Model::skimmer};
    for(unsigned size:{2u,3u,4u}) {
        Grid race(course,std::span(models).first(size)),replica(course,std::span(models).first(size));
        std::array<unsigned,Grid::capacity> airborne{};
        while(!race.finished()) {
            std::array<Input,Grid::capacity> inputs{};
            for(unsigned i=0;i<size;++i) {
                inputs[i]=bot_input(course,race.pilots()[i],i,&race.water());
                airborne[i]+=!race.pilots()[i].ski().on_water;
            }
            race.step(inputs);replica.step(inputs);
            require(race.digest()==replica.digest(),"Grid state diverged on identical inputs");
        }
        for(unsigned i=0;i<size;++i) {
            const auto& rider=race.pilots()[i];
            std::cout<<size<<" seats, rider "<<i<<": "<<rider.next_gate()<<" gates, "<<
                rider.recoveries()<<" recoveries, "<<airborne[i]<<" airborne ticks\n";
            require(rider.finished() && rider.recoveries()==0 && airborne[i]>0,"A bot failed to clear the wave course cleanly");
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
        require(shortcut.finished() && safe.finished(),"Both lines must clear all 16 buoy gates");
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
}

int main() {
    try {
        check_surface();check_chase();check_jump_camera();check_tricks();check_pivot_and_trim();check_run();check_grid();check_routes();
        const Course course;
        const std::array models{Model::skimmer,Model::switchback,Model::skimmer,Model::switchback};
        for(const auto speed:{srf::EventSpeed::entry,srf::EventSpeed::sport,srf::EventSpeed::pro}) {
            Grid grid(course,models,speed);
            for(unsigned tick=0;tick<Run::rate*160 && !grid.finished();++tick) {
                std::array<Input,4> inputs{};
                for(unsigned seat=0;seat<inputs.size();++seat)inputs[seat]=bot_input(course,grid.pilots()[seat],seat,&grid.water());
                grid.step(inputs);
            }
            for(const auto& rider:grid.pilots())require(rider.finished() && rider.recoveries()==0,
                "Each watercraft class must clear every gate without recovery");
        }
        return 0;
    }
    catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
}
