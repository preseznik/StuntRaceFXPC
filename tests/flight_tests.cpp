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
    require(start.position==course.start_finish().center && run.next_gate()==0,
        "The fly-in must hand over control at the shared start and finish ring");
    run.set_paused(true);
    run.step({0,0,false,false,false,true});
    require(run.craft()==start && run.time_ticks()==0 && run.recoveries()==0,"Paused input moved the jet");
    run.set_paused(false);
    run.step({0,0,false,false,false,true});
    require(run.recoveries()==1 && run.time_ticks()==Run::recovery_penalty+1 && run.craft()==start,"Reset did not apply its penalty");
    run.restart();
    const auto approach=run.craft();
    require(length(approach.position-start.position)>100 && run.time_ticks()==0 &&
        run.countdown()==Run::countdown_ticks,"Restart did not restore the moving approach");
    for(unsigned i=0;i<Run::countdown_ticks/2;++i)run.step({1,-1,true,false,true,false,true});
    require(run.approach_progress()==.5f && length(run.craft().position-start.position)<length(approach.position-start.position) &&
        run.next_gate()==0 && run.time_ticks()==0,"The intro should fly toward the grid before timing or input begins");
    for(unsigned i=0;i<Run::countdown_ticks/2;++i)run.step({});
    require(run.craft()==start,"The intro did not end at the original racing start pose");
    for(unsigned i=0;i<Run::rate*5 && run.recoveries()==0;++i)run.step({0,-1});
    while(run.down_ticks())run.step({});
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
            !course.blocked(course.gates[Course::summit_gate].center),"The summit ring must clear the crater");
}

void pickup_paths(const Course& course) {
    for(unsigned i=0;i<course.boost_pickups.size();++i) {
        const auto& pickup=course.boost_pickups[i];
        const auto entry=course.gates[pickup.after_gate].center,next=course.gates[pickup.after_gate+1].center;
        require(!course.blocked(pickup.position) && dot(pickup.position-entry,next-entry)>0 &&
            length(pickup.position-entry)<length(pickup.position-next),"A refill must sit in open air just after its ring");
    }
    const auto& pickup=course.boost_pickups.front();
    const auto leg=pickup.after_gate+1;
    for(auto speed:{srf::EventSpeed::entry,srf::EventSpeed::sport,srf::EventSpeed::pro}) {
        Run run(course,0,1,speed);
        bool pulled=false,filled=false;
        for(unsigned step=0;step<Run::rate*35 && run.next_gate()<=leg && !filled;++step) {
            auto input=reference_input(course,run);
            input.boost=run.next_gate()==leg;
            run.step(input);
            if(run.next_gate()<leg)require(!run.pickup_pulling(0),"The pickup attached before the qualifying ring");
            pulled|=run.pickup_pulling(0) && run.pickup_position(0)!=pickup.position;
            if(!run.pickup_active(0))filled=run.craft().boost_charge==1.f && run.refill_notice();
        }
        require(pulled && filled && !run.recoveries(),"The boost pickup must pull in and refill a nearby jet");
        run.step({0,0,false,false,false,true});
        require(!run.pickup_active(0),"Recovery regenerated an already collected refill");
        run.restart();
        require(run.pickup_active(0),"Restart did not restore the boost pickup");
    }
}

void splashdown(const Course& course) {
    Run run(course);
    countdown(run);
    const auto spawn=run.craft();
    for(unsigned i=0;i<Run::rate;++i)run.step({1.f,0});
    for(unsigned i=0;i<Run::rate*5 && !run.water_impact();++i)run.step({0,-.52f});
    require(run.water_impact().has_value() && run.down_ticks()==Run::respawn_delay && run.recoveries()==1,
        "Water impact must start a one-second recovery");
    require(std::ranges::any_of(run.wake(),[](const auto& mark){return mark.tick!=0;}),
        "The low approach must leave a wake");
    run.step({});
    require(run.craft().position.y<run.water_impact()->position.y && !run.protected_from_hits(),
        "The jet must submerge before it respawns");
    for(unsigned i=1;i<Run::respawn_delay;++i)run.step({});
    require(!run.down_ticks() && run.craft()==spawn && run.protected_from_hits(),"Splashdown must return to the checkpoint");
    bool shown=false,hidden=false;
    for(unsigned i=0;i<Run::reset_protection/2;++i) {
        shown|=run.visible();hidden|=!run.visible();
        run.step({});
    }
    require(shown && hidden,"The respawned jet must blink");
}

void maneuvers_and_crashes(const Course& course) {
    Run airborne(course);
    for(unsigned i=0;i<Run::countdown_ticks;++i)airborne.step({});
    auto place=[](Run& run,Vec p,float yaw,float pitch=0) {
        auto& craft=const_cast<Craft&>(run.craft());
        craft.position=p;craft.yaw=yaw;craft.pitch=pitch;craft.bank=0;
    };
    const Vec origin{-1490,450,-960};
    place(airborne,origin,0);
    const auto action=[](float turn,float climb) {
        Input input{};input.turn=turn;input.climb=climb;input.maneuver=true;
        return input;
    };
    for(float side:{-1.f,1.f}) {
        auto roll=airborne;
        roll.step(action(-side,0));roll.step(action(side,0));
        require(roll.maneuver()==Maneuver::barrel_roll,"An opposite horizontal flick did not start a barrel roll");
        float bank=0;
        for(unsigned i=0;i<Run::rate && roll.maneuver()!=Maneuver::none;++i) {
            bank=std::max(bank,std::abs(roll.craft().bank));
            roll.step({});
        }
        require(roll.maneuver()==Maneuver::none && bank>6 && (roll.craft().position.x-origin.x)*side>46.f &&
                std::abs(roll.craft().yaw)<.01f,"A roll must translate sideways, go fully inverted, and keep heading");
        auto direct=airborne;
        Input shoulder{};shoulder.side_action=int(side);
        direct.step(shoulder);
        require(direct.maneuver()==Maneuver::barrel_roll,"A shoulder press should start a roll without the modifier");
        for(unsigned tick=0;tick<Run::rate*2;++tick)direct.step(shoulder);
        require(direct.maneuver()==Maneuver::none && (direct.craft().position.x-origin.x)*side>46.f &&
                std::abs(direct.craft().position.x-origin.x)<49.f,"Holding a shoulder should trigger one roll in its direction");
        direct.step({});direct.step(shoulder);
        require(direct.maneuver()==Maneuver::barrel_roll,"Releasing and pressing again should start another roll");
    }
    for(bool reverse:{false,true}) {
        auto loop=airborne;
        loop.step(action(0,-1));loop.step(action(0,1));
        require(loop.maneuver()==Maneuver::loop,"Down then up did not start a loop");
        float peak=origin.y;
        bool half=false;
        for(unsigned i=0;i<3*Run::rate && loop.maneuver()!=Maneuver::none;++i) {
            loop.step(action(0,reverse && i>Run::rate?0.f:1.f));
            peak=std::max(peak,loop.craft().position.y);
            half|=loop.maneuver()==Maneuver::half_loop_exit;
        }
        require(loop.maneuver()==Maneuver::none && half==reverse && peak>origin.y+70.f &&
                dot(forward(loop.craft().yaw,loop.craft().pitch),Vec{0,0,reverse?-1.f:1.f})>.99f &&
                std::abs(loop.craft().bank)<.01f && !loop.recoveries(),"The loop should end level on the selected heading");
    }
    const auto& gate=course.gates[0];
    const auto side=unit(cross(Vec{0,1,0},gate.direction));
    const auto yaw=std::atan2(gate.direction.x,gate.direction.z);
    auto miss=airborne;
    place(miss,gate.center+side*110.f-gate.direction*.4f,yaw);
    miss.step({});
    require(!miss.missed_checkpoint() && miss.next_gate()==0,"The warning should wait until the missed ring is far away");
    place(miss,gate.center+side*200.f+gate.direction*100.f,yaw);
    require(miss.missed_checkpoint(),"Leaving a ring behind should activate the warning");
    place(miss,gate.center-gate.direction*.4f,yaw);
    miss.step({});
    require(!miss.missed_checkpoint() && miss.next_gate()==1,"The warning should clear after a correct crossing");

    auto crash=airborne;
    const auto altitude=course.altitude(Course::crater.x,Course::crater.z);
    place(crash,{Course::crater.x,altitude+30.f,Course::crater.z},0,-.64f);
    for(unsigned tick=0;tick<Run::rate && !crash.down_ticks();++tick)crash.step({0,-1});
    require(crash.ground_impact() && !crash.water_impact() && crash.down_ticks()==Run::respawn_delay &&
            crash.visible() && crash.recoveries()==1,"Land contact must start a visible crash with a reset delay");
    for(unsigned tick=1;tick<Run::respawn_delay;++tick)crash.step({});
    require(crash.down_ticks()==1 && crash.ground_impact() && !crash.visible(),
            "The crash fire should stay visible after the wreck disappears");
    crash.step({});
    require(!crash.down_ticks() && !crash.ground_impact() && crash.protected_from_hits() && crash.recoveries()==1,
            "A ground crash must use the delayed, protected respawn");
    bool shown=false,hidden=false;
    for(unsigned tick=0;tick<Run::reset_protection/2;++tick) {
        shown|=crash.visible();hidden|=!crash.visible();
        crash.step({});
    }
    require(shown && hidden,"The ground-crash respawn must blink");
}

void dogfight_ring(const Course& course) {
    Grid field(course,4,srf::EventSpeed::entry,1);
    for(unsigned i=0;i<4;++i) {
        const auto p=field.pilots()[i].craft().position;
        require(!course.blocked(p) && length(p-Course::arena)>1500,"Dogfight spawns must ring the island in open air");
        for(unsigned j=0;j<i;++j)
            require(length(p-field.pilots()[j].craft().position)>2000,"The Dogfight spawn points should be widely spaced");
    }
    for(const auto& shield:Course::shields)
        require(!course.blocked(shield,25.f),"A shield is inside terrain");
    for(const auto& ring:Course::dogfight_rings) {
        require(std::hypot(ring.center.x,ring.center.z)<Course::arena_radius &&
                !course.blocked(ring.center-Vec{0,ring.radius,0}),"A surge ring is below terrain or outside the arena");
        for(float direction:{-1.f,1.f}) {
            Run pilot(course,0,1,srf::EventSpeed::entry,RunMode::dogfight);
            for(unsigned tick=0;tick<Run::countdown_ticks;++tick)pilot.step({});
            auto& craft=const_cast<Craft&>(pilot.craft());
            const auto heading=ring.direction*direction;
            craft.position=ring.center-heading*.5f;
            craft.yaw=std::atan2(heading.x,heading.z);craft.pitch=0;
            pilot.step({});
            require(pilot.surge_ticks()==Run::surge_duration && pilot.craft().boosting &&
                    pilot.craft().speed>258.f*pilot.power(),"A surge ring must give more speed than normal boost from either side");
            pilot.step({0,0,false,true});
            require(!pilot.surge_ticks() && !pilot.craft().boosting,"Braking must let a pilot cut the surge short");
        }
    }
    require(Run::max_health>=150 && Run::pulse_damage<=10,"Dogfight needs a longer time to kill");
}

void dogfight_coop(const Course& course) {
    Grid match(course,4,srf::EventSpeed::entry,0,3,DogfightDifficulty::easy,true);
    auto peer=match;
    std::array<unsigned,Grid::coop_waves> wave_sizes{};
    bool saw_reinforcements=false;
    for(unsigned tick=0;tick<Run::rate*240 && !match.finished();++tick) {
        if(!match.reinforcement_ticks())wave_sizes[match.wave()-1]=unsigned(match.enemies().size());
        saw_reinforcements|=match.reinforcement_ticks()!=0;
        std::array<Input,Grid::capacity> inputs{};
        for(unsigned seat=0;seat<inputs.size();++seat)inputs[seat]=match.controls_for(seat);
        match.step(inputs);peer.step(inputs);
        require(match.digest()==peer.digest(),"Co-op enemy state and reinforcement timers must replay deterministically");
    }
    require(wave_sizes==std::array{2u,3u,4u,5u,6u} && saw_reinforcements,"Co-op must grow each enemy wave after a break");
    require(match.finished() && match.winner()==0 && match.waves_cleared()==Grid::coop_waves,"The squad should win by clearing every wave");
    match.restart();
    require(!match.finished() && match.squad_alive()==4 && match.waves_cleared()==0 && match.enemies_left()==2,
        "A Co-op retry must restart the squad and enemy count");

    for(unsigned tick=0;tick<Run::countdown_ticks;++tick)match.step(std::array<Input,4>{});
    const auto place=[](const Run& p,Vec at) {
        auto& craft=const_cast<Craft&>(p.craft());
        craft.position=at;craft.yaw=craft.pitch=craft.bank=0;
    };
    const Vec start{-1400,600,-1520};
    place(match.pilots()[0],start);place(match.pilots()[1],start+Vec{0,0,30});
    place(match.pilots()[2],start+Vec{220,0,0});place(match.pilots()[3],start+Vec{-220,0,0});
    place(match.enemies()[0],start+Vec{0,0,115});place(match.enemies()[1],start+Vec{280,0,115});
    const auto enemy_hull=match.enemies()[0].health();
    std::array<Input,Grid::capacity> fire{};fire[0].fire=true;
    for(unsigned tick=0;tick<60;++tick)match.step(fire);
    require(match.pilots()[1].health()==Run::max_health && match.enemies()[0].health()<enemy_hull,
        "Squad shots must pass through wingmates and still hit enemies");

    Grid endless(course,4,srf::EventSpeed::entry,0,3,DogfightDifficulty::easy,true,0);
    const std::array<Vec,4> scattered{{{-1750,700,-920},{1480,700,-1150},{-680,700,1660},{1850,700,800}}};
    const auto park_squad=[&] {
        for(unsigned i=0;i<scattered.size();++i)place(endless.pilots()[i],scattered[i]);
    };
    for(unsigned tick=0;tick<Run::countdown_ticks;++tick) {park_squad();endless.step(std::array<Input,4>{});}
    for(unsigned wave=1;wave<=10;++wave) {
        require(endless.wave()==wave && endless.enemies_left()==wave+1,"Endless waves must keep growing beyond the active enemy cap");
        while(endless.waves_cleared()<wave) {
            for(const auto& enemy:endless.enemies()) {
                for(const auto& pilot:endless.pilots()) {
                    const auto dx=enemy.craft().position.x-pilot.craft().position.x;
                    const auto dz=enemy.craft().position.z-pilot.craft().position.z;
                    require(std::hypot(dx,dz)>=Grid::coop_spawn_clearance,"Every reinforcement must spawn away from every squad pilot");
                }
                place(enemy,{2800,550,0}); // Take this group beyond the arena to exercise the spawn logic without relying on aim.
            }
            require(endless.enemies().size()<=Grid::max_coop_enemies,"Endless waves must bound the active flight grid");
            park_squad();endless.step(std::array<Input,4>{});
        }
        while(endless.reinforcement_ticks()) {park_squad();endless.step(std::array<Input,4>{});}
    }
    require(!endless.finished() && endless.waves_cleared()==10,"Endless must continue once the default and extended wave targets are passed");
}

void mixed_dogfight(const Course& course) {
    Grid match(course,4,srf::EventSpeed::entry,Grid::default_kill_goal,3,DogfightDifficulty::normal);
    std::array<Input,Grid::capacity> inputs{};
    for(unsigned tick=0;tick<Run::rate*180 && !match.finished();++tick) {
        // Two simulated human seats send quantized controls at the LAN frame rate.
        if(tick%8==0)for(unsigned seat=0;seat<2;++seat) {
            auto input=match.controls_for(seat);
            input.turn=std::round(input.turn*127.f)/127.f;
            input.climb=std::round(input.climb*127.f)/127.f;
            inputs[seat]=input;
        }
        for(unsigned seat=2;seat<inputs.size();++seat)inputs[seat]=match.controls_for(seat);
        match.step(inputs);
    }
    require(match.finished() && match.kills(match.winner())==Grid::default_kill_goal,
        "Dogfight bots must break out of a tight chase and finish a mixed LAN match");
}

void dogfight(const Course& course) {
    for(unsigned goal:{1u,Grid::default_kill_goal}) {
        Grid match(course,4,srf::EventSpeed::entry,goal),replay(course,4,srf::EventSpeed::entry,goal);
        bool shield_collected=false,shield_absorbed=false,regenerated=false,damaged=false;
        for(unsigned tick=0;tick<Run::rate*360 && !match.finished();++tick) {
            std::array<Input,4> inputs{};
            std::array<float,4> health{};
            std::array<unsigned,4> shields{};
            for(unsigned i=0;i<4;++i) {
                inputs[i]=match.controls_for(i);
                health[i]=match.pilots()[i].health();shields[i]=match.pilots()[i].shield();
            }
            match.step(inputs);replay.step(inputs);
            require(match.digest()==replay.digest(),"Dogfight state must replay deterministically");
            for(unsigned i=0;i<4;++i) {
                const auto& pilot=match.pilots()[i];
                shield_collected|=pilot.shield()>shields[i];
                shield_absorbed|=!pilot.down_ticks() && pilot.shield()<shields[i] && pilot.health()>=health[i];
                regenerated|=!pilot.protected_from_hits() && health[i]>0 && pilot.health()>health[i];
                damaged|=pilot.health()<health[i];
                if(goal==Grid::default_kill_goal && !regenerated && pilot.health()>0 && pilot.health()<Run::max_health &&
                    !pilot.down_ticks() && tick%19==0 && !match.finished()) {
                    auto quiet=match;
                    const auto hurt=pilot.health();
                    std::array<Input,4> coast{};
                    for(auto& input:coast)input.brake=true;
                    bool stayed_alive=true;
                    for(unsigned frame=0;frame<Run::rate*4 && stayed_alive;++frame) {
                        quiet.step(coast);
                        stayed_alive=!quiet.pilots()[i].down_ticks() && !quiet.pilots()[i].protected_from_hits();
                    }
                    regenerated=stayed_alive && quiet.pilots()[i].health()>hurt;
                }
            }
        }
        require(match.finished() && match.winner()<4 && match.kills(match.winner())==goal && damaged,
            "The winner must reach the configured kill limit");
        if(goal==Grid::default_kill_goal) {
            std::cout<<"Dogfight shields collected "<<shield_collected<<", absorbed hits "<<shield_absorbed
                     <<", hull regenerated "<<regenerated<<'\n';
            require(shield_collected && shield_absorbed && regenerated,"Dogfight must use shield pickups and regenerate hull");
        }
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
    for(auto speed:{srf::EventSpeed::entry,srf::EventSpeed::sport,srf::EventSpeed::pro})
    for(unsigned size=2;size<=Grid::capacity;++size) {
        Grid race(course,size,speed);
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

void continuous_trial(const Course& course) {
    Run run(course,0,1,srf::EventSpeed::entry,RunMode::time_trial);
    std::uint64_t first=0;
    for(unsigned tick=0;tick<Run::rate*260 && run.laps().completed()<2;++tick) {
        const auto previous=run.next_gate();
        const auto from=run.craft().position;
        run.step(reference_input(course,run,false,true));
        if(previous!=Course::finish_gate || run.next_gate()!=0)continue;
        require(crosses_gate(course.start_finish(),from,run.craft().position) && run.laps().elapsed(run.time_ticks())==0 &&
                run.laps().last()>0 && !run.countdown() && !run.finished(),"Time trial did not roll straight into the next lap");
        if(run.laps().completed()==1)first=run.laps().last();
    }
    require(run.laps().completed()==2 && run.laps().best()==std::min(first,run.laps().last()) &&
            run.recoveries()==0,"Time trial best time did not follow two full laps");
    run.restart();
    require(run.laps().completed()==0 && run.laps().best()==0,"Restart carried over time trial records");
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
        if(run.finished())require(previous==Course::finish_gate &&
            crosses_gate(course.start_finish(),before,run.craft().position),
            "The race finished without returning through the takeoff ring");
    }
    if(!run.finished()) {
        const auto p=run.craft().position;
        std::cerr<<"Incomplete lap after "<<run.next_gate()<<" gates at "<<p.x<<','<<p.y<<','<<p.z<<'\n';
    }
    require(run.finished() && run.craft()==replay.craft() && run.time_ticks()==replay.time_ticks(),
            "The complete flight must replay deterministically");
    const auto seconds=double(run.time_ticks())/Run::rate;
    std::cout<<(digital?"Keyboard":"Analog")<<(boost?" boosted":"")<<" lap: "<<seconds
             <<" seconds, peak "<<peak_speed*3.6f<<" km/h\n";
    require(seconds>=44 && seconds<=90,"Lap outside the target time");
    require(boost?peak_speed>305:peak_speed>=135 && peak_speed<=140,"Flight speed outside the target range");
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
        splashdown(course);
        maneuvers_and_crashes(course);
        dogfight_ring(course);
        dogfight(course);
        dogfight_coop(course);
        mixed_dogfight(course);
        opponent_hits(course);
        bot_grids(course);
        pickup_paths(course);
        continuous_trial(course);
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
