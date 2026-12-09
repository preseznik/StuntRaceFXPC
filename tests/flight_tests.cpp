#include "srf/flight.hpp"
#include <algorithm>
#include <cmath>
#include <iostream>
#include <numbers>
#include <stdexcept>

namespace {
using namespace srf::flight;
void require(bool ok,const char* message) {
    if(!ok)throw std::runtime_error(message);
}
void countdown(Run& run) { for(unsigned i=0;i<Run::countdown_ticks;++i)run.step({}); }

void independent_checks(const Course& course) {
    const Gate plane{{0,10,0},{0,0,1},18};
    require(crosses_gate(plane,{0,10,-300},{0,10,300}),"Fast segment must count once");
    require(!crosses_gate(plane,{0,10,4},{0,10,-4}),"Crossing in reverse counts");
    require(!crosses_gate(plane,{7,10,-4},{7,10,4}),"Clipping the edge counts");
    require(!crosses_gate(plane,{0,10,0},{0,10,4}),"Leaving the gate counts twice");
    require(!crosses_gate(plane,{12,10,-4},{0,10,-3}),"Moving along the gate counts");

    Run run(course);
    countdown(run);
    require(run.countdown()==0 && run.time_ticks()==0,"Countdown added to race time");
    const auto start=run.craft();
    run.set_paused(true);
    run.step({0,0,false,false,false,true});
    require(run.craft()==start && run.time_ticks()==0 && run.recoveries()==0,"Paused input moved the jet");
    run.set_paused(false);
    run.step({0,0,false,false,false,true});
    require(run.recoveries()==1 && run.time_ticks()==Run::recovery_penalty+1 && run.craft()==start,"Reset did not apply its penalty");
    run.restart();
    require(run.craft()==start && run.time_ticks()==0 && run.countdown()==Run::countdown_ticks,"Restart retained race state");
    countdown(run);
    for(unsigned i=0;i<Run::rate*5 && run.recoveries()==0;++i)run.step({0,-1});
    require(run.recoveries()==1 && run.craft()==start,"Impact did not return the jet to a viable flight pose");

    const auto center=course.tunnel_center(.5f);
    require(course.inside_tunnel(center) && !course.blocked(center),"Tunnel axis is obstructed");
    require(course.altitude(center.x,center.z)>center.y+Course::tunnel_radius,"Tunnel needs a roof through the volcano flank");
    require(course.blocked(course.tunnel_wall(.5f,-std::numbers::pi_v<float>/2)),"Tunnel floor has no collision");
    for(unsigned end=0;end<2;++end) {
        const auto mouth=course.tunnel_center(float(end));
        require(course.terrain_height(mouth.x,mouth.z,false)<mouth.y-Course::tunnel_radius &&
                course.terrain_height(mouth.x,mouth.z,true)>mouth.y+Course::tunnel_radius,
                "Portal cliff must span the full opening");
        require(!course.blocked(mouth) && course.blocked(mouth+Vec{101,0,0}),"Portal collision disagrees with the opening");
    }
    require(course.blocked(Course::lake+Vec{0,2,0}),"Lake surface has no collision");
    require(course.blocked(Course::carrier+Vec{0,20,0}),"Carrier deck has no collision");
    require(course.altitude(Course::carrier.x,Course::carrier.z+77.f)<-35.f,"Carrier must sit in deep water");
    require(length(course.gates[Course::summit_gate].center-Course::crater)>500 &&
            !course.blocked(course.gates.back().center),"The finale must clear the crater");
}

void pickup_paths(const Course& course) {
    constexpr std::array<unsigned,Course::boost_pickups.size()> legs{2,5,16,3,8,13,18};
    for(unsigned i=0;i<legs.size();++i) {
        Run run(course);
        require(!course.blocked(Course::boost_pickups[i]),"Pickup is embedded in terrain");
        bool filled=false;
        for(unsigned step=0;step<Run::rate*130 && run.next_gate()<=legs[i];++step) {
            auto input=reference_input(course,run);
            if(run.next_gate()==legs[i] && run.pickup_active(i)) {
                const auto& craft=run.craft();
                const auto delta=Course::boost_pickups[i]-craft.position;
                const auto yaw=std::remainder(std::atan2(delta.x,delta.z)-craft.yaw,2*std::numbers::pi_v<float>);
                const auto pitch=std::atan2(delta.y,std::hypot(delta.x,delta.z));
                input.turn=std::clamp(yaw*2.7f,-1.f,1.f);
                input.climb=std::clamp((pitch+1.25f*(pitch-craft.pitch))/.66f,-1.f,1.f);
                input.boost=std::abs(yaw)<.12f;
                input.brake=std::abs(yaw)>.6f;
            }else if(filled && std::abs(input.turn)>.65f)input.brake=true;
            const auto before=run.pickup_active(i);
            run.step(input);
            if(before && !run.pickup_active(i))filled=run.craft().boost_charge==1.f && run.refill_notice();
            if(run.recoveries()) {
                const auto p=run.craft().position;
                std::cerr<<"Pickup "<<i<<" recovery at ring "<<run.next_gate()<<" after "<<step<<" ticks, reset at "<<p.x<<','<<p.y<<','<<p.z<<'\n';
                break;
            }
        }
        if(!filled || run.next_gate()<=legs[i])std::cerr<<"Pickup "<<i<<", filled="<<filled<<", ring="<<run.next_gate()<<'\n';
        require(filled && !run.recoveries() && run.next_gate()>legs[i],"Boost detour did not refill and rejoin the ring route");
        run.step({0,0,false,false,false,true});
        require(!run.pickup_active(i),"Recovery regenerated an already collected refill");
        run.restart();
        require(run.pickup_active(i),"Restart did not restore the boost pickup");
    }
}

void flight_controls(const Course& course) {
    Run normal(course),braking(course);
    countdown(normal);countdown(braking);
    const auto initial=normal.craft().yaw;
    for(unsigned i=0;i<50;++i) {
        normal.step({.8f});
        Input input{.8f};input.brake=true;
        braking.step(input);
    }
    require(braking.craft().speed<normal.craft().speed && std::abs(braking.craft().yaw-initial)>
            1.4f*std::abs(normal.craft().yaw-initial),"Braking should tighten the turn through speed and yaw rate");

    Run armed(course),control(course);
    countdown(armed);countdown(control);
    for(unsigned i=0;i<70;++i) {
        auto input=reference_input(course,armed);
        control.step(input);
        input.fire=true;
        armed.step(input);
    }
    require(std::ranges::any_of(armed.pulses(),[](const auto& shot){return shot.ticks_left>0;}),"Fire made no visible pulse");
    require(armed.craft()==control.craft() && armed.next_gate()==control.next_gate(),"Firing changed its own craft or progress");
    for(unsigned i=0;i<Run::pulse_lifetime;++i)armed.step(reference_input(course,armed));
    require(std::ranges::none_of(armed.pulses(),[](const auto& shot){return shot.ticks_left>0;}),"Expired pulse persisted");

    armed.restart();countdown(armed);
    bool splash=false;
    for(unsigned i=0;i<120 && !splash;++i) {
        Input dive{};dive.climb=-.62f;dive.fire=true;
        armed.step(dive);
        splash=std::ranges::any_of(armed.impacts(),[](const auto& hit){return hit.ticks_left>0 && !hit.on_pilot;});
    }
    require(splash && armed.recoveries()==0,"A ground or water strike should produce a splash before the jet reaches it");
}

void opponent_hits(const Course& course) {
    Grid race(course,2),replay(course,2);
    std::array<Input,2> inputs{};
    for(unsigned i=0;i<Run::countdown_ticks;++i) {race.step(inputs);replay.step(inputs);}
    const auto& shooter=race.pilots()[0];
    const auto& opponent=race.pilots()[1];
    bool hit=false;
    for(unsigned i=0;i<Run::rate*5 && !hit;++i) {
        const auto& target=opponent.craft();
        auto toward=target.position-shooter.craft().position;
        toward=toward+forward(target.yaw,target.pitch)*(length(toward)*target.speed/768.f);
        const auto yaw=std::remainder(std::atan2(toward.x,toward.z)-shooter.craft().yaw,2*std::numbers::pi_v<float>);
        inputs[0]={std::clamp(yaw*2.7f,-1.f,1.f)};
        inputs[0].brake=i<Run::rate || std::abs(yaw)>.5f;
        inputs[0].fire=std::abs(yaw)<.12f;
        inputs[1]=reference_input(course,opponent);
        inputs[1].accelerate=true;
        const auto speed=target.speed;
        race.step(inputs);replay.step(inputs);
        require(race.digest()==replay.digest(),"Combat replay diverged");
        hit=opponent.slowed();
        if(hit)require(opponent.craft().speed<speed*.72f && !shooter.slowed(),"Only the struck opponent should lose speed");
    }
    require(hit && std::ranges::any_of(shooter.impacts(),[](const auto& impact){return impact.ticks_left>0 && impact.on_pilot;}),
            "Shot missed the opponent or did not make an impact");
    for(unsigned i=0;i<Run::slowdown_ticks;++i) {
        require(opponent.slowed(),"Slowdown expired early");
        inputs={reference_input(course,shooter),reference_input(course,opponent)};
        race.step(inputs);
    }
    require(!opponent.slowed(),"Slowdown must expire after one second");
}

void bot_grids(const Course& course) {
    for(unsigned size=2;size<=Grid::capacity;++size) {
        Grid race(course,size);
        while(!race.finished()) {
            std::array<Input,Grid::capacity> inputs{};
            for(unsigned i=0;i<size;++i)inputs[i]=bot_input(course,race.pilots()[i],i);
            race.step(inputs);
        }
        require(race.winner()<size && std::ranges::all_of(race.pilots(),[](const auto& pilot){
            return pilot.finished() && pilot.recoveries()==0;
        }),"Flight opponent failed to finish a clean race");
        std::cout<<size<<" pilot grid completed, winner seat "<<race.winner()+1<<'\n';
    }
}

double timed_lap(const Course& course,bool digital,bool boost=false) {
    Run run(course),replay(course);
    float peak_speed=0;
    for(unsigned i=0;i<Run::rate*140 && !run.finished();++i) {
        const auto previous=run.next_gate();
        const auto before=run.craft().position;
        const auto input=reference_input(course,run,digital,boost);
        run.step(input);replay.step(input);
        peak_speed=std::max(peak_speed,run.craft().speed);
        if(run.recoveries())std::cerr<<"Recovery after "<<previous<<" gates at tick "<<i
            <<" near "<<before.x<<','<<before.y<<','<<before.z<<'\n';
        require(run.recoveries()==0,"The reference run hit the island or tunnel");
        require(run.next_gate()<=previous+1,"One step advanced multiple gates");
    }
    if(!run.finished()) {
        const auto p=run.craft().position;
        std::cerr<<"Incomplete lap after "<<run.next_gate()<<" gates at "<<p.x<<','<<p.y<<','<<p.z<<'\n';
    }
    require(run.finished() && run.craft()==replay.craft() && run.time_ticks()==replay.time_ticks(),
            "The complete flight must replay deterministically");
    for(unsigned i=0;i<Course::boost_pickups.size();++i)
        require(run.pickup_active(i),"The direct racing line collected an optional boost pickup");
    const auto seconds=double(run.time_ticks())/Run::rate;
    std::cout<<(digital?"Keyboard":"Analog")<<(boost?" boosted":"")<<" lap: "<<seconds
             <<" seconds, peak "<<peak_speed*3.6f<<" km/h\n";
    require(seconds>=60 && seconds<=105,"Lap outside the target time");
    require(boost?peak_speed>235:peak_speed>=105 && peak_speed<=108,"Flight speed outside the target range");
    const auto time=run.time_ticks();
    run.step({0,0,false,false,false,true});
    require(run.time_ticks()==time && run.recoveries()==0,"Finish did not lock the result");
    return seconds;
}
}

int main() {
    try {
        const Course course;
        independent_checks(course);
        flight_controls(course);
        opponent_hits(course);
        bot_grids(course);
        pickup_paths(course);
        const auto cruise=timed_lap(course,false);
        timed_lap(course,true);
        require(timed_lap(course,false,true)<cruise-5,"Boost must save time over a clean lap");
        std::uint64_t prior=0;
        for(const auto speed:{srf::EventSpeed::entry,srf::EventSpeed::sport,srf::EventSpeed::pro}) {
            Run run(course,0,1,speed);
            for(unsigned tick=0;tick<Run::rate*140 && !run.finished();++tick)
                run.step(reference_input(course,run,false,true));
            require(run.finished() && run.recoveries()==0,"Each flight class must clear every ring without recovery");
            require(!prior || run.time_ticks()<prior,"The flight speed classes must get faster");
            prior=run.time_ticks();
        }
        return 0;
    }catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
}
