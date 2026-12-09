#include "srf/watercraft.hpp"
#include <algorithm>
#include <bit>
#include <cmath>
#include <numbers>
#include <stdexcept>

namespace srf::watercraft {
namespace {
constexpr float tau=2*std::numbers::pi_v<float>,dt=1.f/Run::rate;
constexpr unsigned flick_window=42,dive_descent=20,dive_hold=27,dive_ascent=42;
constexpr unsigned dive_duration=dive_descent+dive_hold+dive_ascent;
float heading(Vec d){return std::atan2(d.x,d.z);}
float smooth(float t){
    t=std::clamp(t,0.f,1.f);
    return t*t*(3-2*t);
}
float encounter(Wave wave,Vec velocity) {
    return wave.vertical_speed+wave.dx*velocity.x+wave.dz*velocity.z;
}
struct SwellSet { Vec center; float radius_x,radius_z,dx,dz,wavelength,amplitude,speed; };
constexpr std::array<SwellSet,3> swells{{
    {{-306,0,-11},69,110,.38f,-.925f,37,2.20f,7.8f},
    {{-21,0,219},117,66,-.942f,.336f,41,2.52f,8.2f},
    {{277,0,6},66,109,-.37f,.929f,35,2.16f,7.5f}
}};

float island(float x,float z,Vec center,float width,float depth,float peak) {
    const auto u=(x-center.x)/width,v=(z-center.z)/depth;
    const auto angle=std::atan2(v,u);
    const auto radius=std::hypot(u,v)/(1+.14f*std::sin(3*angle+.7f)+.067f*std::cos(5*angle));
    const auto beach=8*(1-radius);
    const auto hill=peak*std::pow(std::max(0.f,1-radius*1.17f),1.35f);
    return beach+hill;
}
}

Wave surface(float x,float z,float seconds) {
    struct Swell { float dx,dz,wavelength,amplitude,speed,phase; };
    constexpr std::array<Swell,3> swells{{{.82f,.57f,46.f,1.10f,8.2f,0.f},
        {-.34f,.94f,27.f,.55f,6.8f,1.26f},{.97f,-.24f,13.f,.21f,4.7f,2.4f}}};
    const auto raw_exposure=.65f+(z+.31f*x)/360.f;
    const auto exposure=std::clamp(raw_exposure,.29f,1.f);
    const auto exposure_gradient=raw_exposure==exposure?1.f/360.f:0.f;
    Wave wave;
    for(const auto swell:swells) {
        const auto k=tau/swell.wavelength;
        const auto angle=k*(x*swell.dx+z*swell.dz-swell.speed*seconds)+swell.phase;
        const auto magnitude=swell.amplitude*exposure;
        const auto gradient=magnitude*k*(std::cos(angle)+.26f*std::cos(2*angle));
        const auto shape=std::sin(angle)+.13f*std::sin(2*angle);
        wave.height+=magnitude*shape;
        wave.dx+=gradient*swell.dx+exposure_gradient*.31f*swell.amplitude*shape;
        wave.dz+=gradient*swell.dz+exposure_gradient*swell.amplitude*shape;
        wave.vertical_speed-=gradient*swell.speed;
    }
    return wave;
}

void WaveField::activate(Vec position,unsigned tick) {
    for(unsigned i=0;i<swells.size();++i) {
        const auto& set=swells[i];
        if(!starts_[i] && std::hypot((position.x-set.center.x)/set.radius_x,(position.z-set.center.z)/set.radius_z)<1.02f)
            starts_[i]=tick;
    }
}

Wave WaveField::sample(float x,float z,float seconds) const {
    auto wave=surface(x,z,seconds);
    for(unsigned i=0;i<swells.size();++i) {
        if(!starts_[i])continue;
        const auto age=seconds-float(starts_[i])/Run::rate;
        if(age<=0)continue;
        const auto& set=swells[i];
        const auto u=(x-set.center.x)/set.radius_x,v=(z-set.center.z)/set.radius_z;
        const auto fade=1-u*u-v*v;
        if(fade<=0)continue;
        const auto onset=std::min(age/1.5f,1.f);
        const auto entry=onset*onset*(3-2*onset);
        const auto entry_rate=4*onset*(1-onset);
        const auto set_pulse=.78f+.22f*std::sin(age*.64f);
        const auto amp=entry*set_pulse*set.amplitude;
        const auto amp_rate=(entry_rate*set_pulse+entry*.1408f*std::cos(age*.64f))*set.amplitude;
        const auto k=tau/set.wavelength;
        const auto phase=k*((x-set.center.x)*set.dx+(z-set.center.z)*set.dz-set.speed*age);
        const auto crest=std::cos(phase)+.27f*std::cos(2*phase);
        const auto gradient=amp*fade*fade*k*(-std::sin(phase)-.54f*std::sin(2*phase));
        const auto height=amp*fade*fade*crest;
        wave.height+=height;
        wave.swell+=height;
        wave.dx+=gradient*set.dx-4*amp*fade*crest*u/set.radius_x;
        wave.dz+=gradient*set.dz-4*amp*fade*crest*v/set.radius_z;
        wave.vertical_speed+=amp_rate*fade*fade*crest-gradient*set.speed;
    }
    return wave;
}

const std::array<Ramp,2> Course::ramps{{
    {{-104,0,-206},flight::unit({-131,0,35}),5.2f,14.f,3.8f,3},
    {{-137,0,198},flight::unit({96,0,27}),4.9f,13.f,3.45f,9}
}};

Vec Ramp::local(Vec point) const {
    const auto delta=point-approach;
    return {delta.x*direction.z-delta.z*direction.x,delta.y,flight::dot(delta,direction)};
}
float Ramp::height(float distance) const {
    const auto t=std::clamp(distance/length,0.f,1.f);
    return .14f+rise*t*(.66f+.34f*t);
}
float Ramp::slope(float distance) const {
    return rise/length*(.66f+.68f*std::clamp(distance/length,0.f,1.f));
}
Vec Course::boat_center() {
    return ramps[0].lip()+ramps[0].direction*11.f;
}

float land_height(float x,float z) {
    const auto main=island(x,z,{0,0,-12},206,131,69);
    const auto north=island(x,z,{-151,0,254},42,26,20);
    const auto sandbar=island(x,z,{212,0,-110},35,53,8);
    const auto west=island(x,z,{-381,0,78},45,31,34);
    const auto beach=Course::ramps[1].local({x,0,z});
    const auto along=(beach.z-Course::ramps[1].length-11.f)/11.f;
    const auto across=(beach.x+23.f)/28.f;
    const auto spit=3.9f*(1-along*along-across*across)-.37f;
    return std::max({main,north,sandbar,west,spit});
}

Course::Course() {
    constexpr std::array<Vec,gate_count> points{{{188,0,-235},{72,0,-235},{-63,0,-217},{-194,0,-182},
        {-275,0,-133},{-311,0,-24},{-303,0,83},{-239,0,162},{-141,0,197},{-45,0,224},
        {69,0,202},{173,0,153},{237,0,86},{274,0,-14},{291,0,-119},{280,0,-211}}};
    for(unsigned i=0;i<points.size();++i) {
        const auto previous=i?points[i-1]:start;
        const auto inbound=flight::unit(points[i]-previous);
        const auto normal=i+1<points.size()?flight::unit(inbound+flight::unit(points[i+1]-points[i])):inbound;
        gates[i]={points[i],normal,i==8 || i==14?13.f:17.f};
    }
}

bool crosses_gate(const Gate& gate,Vec from,Vec to) {
    const auto a=flight::dot(from-gate.center,gate.direction),b=flight::dot(to-gate.center,gate.direction);
    if(a>=0 || b<0)return false;
    const Vec side{gate.direction.z,0,-gate.direction.x};
    const auto crossing=from+(to-from)*(-a/(b-a));
    return std::abs(flight::dot(crossing-gate.center,side))<=gate.half_width-.8f;
}

void Run::reset_ski(const WaveField& water) {
    auto spawn=next_gate_?course_.gates[next_gate_-1].center+course_.gates[next_gate_-1].direction*3.f:Course::start;
    if(!next_gate_ && lane_) {
        const auto forward=flight::unit(course_.gates[0].center-spawn);
        const Vec side{forward.z,0,-forward.x};
        spawn=spawn+side*(lane_%2?4.f:-4.f)-forward*(lane_==3?5.f:1.f);
    }
    spawn.y=water.sample(spawn.x,spawn.z,seconds()).height+.16f;
    ski_={spawn,{},heading(course_.gates[next_gate_].center-spawn)};
    wake_.fill({});
    wake_head_=0;
    flicks_={};stunt_={};trick_used_=false;
}

void Run::restart() {
    countdown_=countdown_ticks;
    next_gate_=recoveries_=time_=scene_ticks_=0;
    water_={};dolphin_={};reset_ski(water_);
}

void Run::read_trick(Input input,Wave water,bool airborne) {
    if(stunt_.kind!=Trick::none && stunt_.kind!=Trick::dive && scene_ticks_-stunt_.started>=stunt_.duration)stunt_={};
    if(!airborne && stunt_.kind==Trick::none)trick_used_=false;
    const auto clearance=ski_.position.y-water.height;
    const bool ready=input.tricks && airborne && !trick_used_ && stunt_.kind==Trick::none && clearance>.30f;
    const auto flick=[&](float value,Flick& state) {
        const int direction=value>.78f?1:value<-.78f?-1:0;
        const bool edge=direction && direction!=state.previous;
        state.previous=direction;
        if(!ready || scene_ticks_-state.tick>flick_window)state.first=0;
        if(!ready || !edge)return 0;
        const auto first=state.first;
        if(first==-direction){state.first=0;return first;}
        state={direction,direction,scene_ticks_};
        return 0;
    };
    const auto vertical=flick(input.trim,flicks_[0]),horizontal=flick(input.steer,flicks_[1]);
    if(!vertical && !horizontal)return;

    const auto relative=ski_.velocity.y-encounter(water,ski_.velocity);
    const auto time_left=(relative+std::sqrt(relative*relative+2*9.81f*clearance))/9.81f;
    const auto kind=vertical<0?Trick::backflip:vertical>0?Trick::dive:
        horizontal<0?Trick::roll_right:Trick::roll_left;
    if(kind!=Trick::dive && time_left<.46f)return;
    const auto duration=unsigned(std::clamp(time_left*.81f,.36f,.69f)*rate);
    stunt_={kind,scene_ticks_,duration,0};trick_used_=true;
}

TrickPose Run::trick_pose() const {
    const auto age=scene_ticks_-stunt_.started;
    if(stunt_.kind==Trick::none)return {};
    if(stunt_.kind==Trick::dive) {
        const auto ascent=stunt_.splash?smooth((float(scene_ticks_-stunt_.splash)-dive_descent-dive_hold)/dive_ascent):0.f;
        const auto tuck=stunt_.splash?1-ascent:smooth(float(age)/21.f);
        const auto pitching=stunt_.splash?std::lerp(-.34f,.28f,ascent):-.72f;
        return {stunt_.kind,pitching*tuck,0,tuck};
    }
    const auto t=std::clamp(float(age)/stunt_.duration,0.f,1.f);
    const auto angle=tau*(.67f*t+.33f*smooth(t));
    const auto tuck=.45f*std::sin(t*tau*.5f);
    if(stunt_.kind==Trick::backflip)return {stunt_.kind,angle,0,tuck};
    return {stunt_.kind,0,stunt_.kind==Trick::roll_left?angle:-angle,tuck};
}

void Run::step(Input input,const WaveField* shared) {
    if(finished())return;
    ++scene_ticks_;
    if(!shared)water_.activate(ski_.position,scene_ticks_);
    const auto& waves=shared?*shared:water_;
    const bool starting=countdown_!=0;
    if(starting)--countdown_;
    else {
        ++time_;
        if(input.recover){++recoveries_;reset_ski(waves);return;}
    }

    const float steer=starting?0:std::clamp(input.steer,-1.f,1.f);
    const float throttle=starting?0:std::clamp(input.throttle,0.f,1.f);
    const float trim=starting?0:std::clamp(input.trim,-1.f,1.f);
    const bool brake=!starting && input.brake,stand=model_==Model::switchback;
    const auto speed=std::hypot(ski_.velocity.x,ski_.velocity.z);
    const auto current_water=waves.sample(ski_.position.x,ski_.position.z,seconds());
    read_trick(input,current_water,!starting && !ski_.on_water && !ski_.on_ramp && !ski_.submerged);
    const auto grip=ski_.on_water || ski_.on_ramp?1.f:ski_.submerged?.43f:.14f;
    const auto yaw_rate=grip*std::lerp(.42f,(brake?1.83f:1.55f)*(stand?1.12f:1.f),std::min(speed/5.5f,1.f));
    ski_.yaw=std::remainder(ski_.yaw+steer*yaw_rate*dt,tau);
    const auto forward=flight::forward(ski_.yaw,0);
    const Vec side{forward.z,0,-forward.x};
    const auto forward_speed=flight::dot(ski_.velocity,forward),slide=flight::dot(ski_.velocity,side);
    const auto drive=throttle*std::max(0.f,(stand?9.25f:8.6f)*power_-(stand?.225f:.185f)*forward_speed);
    const auto drag=forward_speed*(brake?.92f:ski_.submerged?.35f:.145f);
    ski_.velocity=ski_.velocity+(forward*((drive-drag)*grip)+side*(-slide*3.35f*grip))*dt;
    const auto ahead=ski_.position+Vec{ski_.velocity.x,0,ski_.velocity.z}*dt;
    const auto sample=[&](float fore,float port){
        const auto point=ahead+forward*fore+side*port;
        return waves.sample(point.x,point.z,seconds());
    };
    const float bow=stand?1.09f:1.28f,beam=stand?.43f:.57f;
    const auto front=sample(bow,0),rear=sample(-bow,0),left=sample(0,-beam),right=sample(0,beam);
    const auto lift=[&](const Wave& wave,float hull) {
        const auto depth=wave.height+.41f-hull;
        if(depth<-.035f)return 0.f;
        const auto damping=brake || ski_.trim<-.25f?8.f:6.f;
        return std::clamp(36*depth+damping*(wave.vertical_speed-ski_.velocity.y),0.f,54.f);
    };
    const auto lift_sum=ski_.submerged?0.f:lift(front,ski_.position.y+bow*ski_.pitch)+lift(rear,ski_.position.y-bow*ski_.pitch)+
                        lift(left,ski_.position.y-beam*ski_.roll)+lift(right,ski_.position.y+beam*ski_.roll);
    const bool was_on_water=ski_.on_water;
    ski_.on_water=lift_sum>1.f;
    const auto angular_response=ski_.on_water?6.6f:1.35f;
    ski_.trim+=(trim-ski_.trim)*std::min(1.f,(stand?9.f:6.5f)*dt);
    const auto slope=(front.height-rear.height)/(2*bow);
    const auto pitch=std::clamp((ski_.on_water?slope:0)+.035f*throttle+
        ski_.trim*(stand?.40f:.33f),-.58f,.58f);
    const auto roll=std::clamp((right.height-left.height)/(2*beam)-steer*.36f*std::min(speed/12.f,1.f),-.65f,.65f);
    ski_.pitch+=(pitch-ski_.pitch)*(ski_.on_water?angular_response:3.3f)*dt;
    ski_.roll+=(roll-ski_.roll)*angular_response*dt;
    ski_.velocity.y+=(lift_sum*.25f-9.81f)*dt;
    if(was_on_water) {
        // Keep the rise encountered under the bow until the tail leaves the
        // crest. The slope directly under the tail can already be receding.
        const auto front_rise=encounter(front,ski_.velocity);
        const auto tail_rise=encounter(rear,ski_.velocity);
        ski_.crest_rise=std::max(ski_.crest_rise-2.8f*dt,std::clamp(front_rise,0.f,7.f));
        if(speed>10.f && ski_.trim>.20f && ski_.velocity.y>.25f &&
           front_rise<.32f && tail_rise>.16f && ski_.crest_rise>1.0f) {
            // Pulling up as the bow crosses the crest releases the tail with
            // some of the upward speed built on the face of the wave.
            ski_.velocity.y+=std::min(3.9f,ski_.crest_rise*ski_.trim*(stand?2.16f:1.75f));
            ski_.on_water=false;
            ski_.crest_rise=0;
        }else if(!ski_.on_water) {
            if(ski_.velocity.y>0)ski_.velocity.y*=1-.46f*std::max(0.f,-ski_.trim);
            ski_.crest_rise=0;
        }
    }
    if(!was_on_water && ski_.on_water && ski_.velocity.y< -1.6f) {
        const auto mismatch=std::max(0.f,std::abs(ski_.pitch-slope)-.13f);
        const auto retained=1-std::min(.21f,mismatch*.32f);
        ski_.velocity.x*=retained;
        ski_.velocity.z*=retained;
    }
    if(stunt_.kind==Trick::dive && !stunt_.splash)ski_.velocity.y-=2.2f*dt;
    auto next=ski_.position+ski_.velocity*dt;
    const bool rode_ramp=ski_.on_ramp;
    ski_.on_ramp=false;
    const auto water=waves.sample(next.x,next.z,seconds());
    if(!starting) {
        for(const auto& ramp:Course::ramps) {
            const auto prior=ramp.local(ski_.position),at=ramp.local(next);
            if(std::abs(at.x)>ramp.width*.5f || at.z<0 || prior.z>ramp.length || at.z<prior.z)continue;
            const auto deck=waves.sample(ramp.approach.x,ramp.approach.z,seconds());
            const auto height=ramp.height(at.z)+deck.height;
            const auto approach=flight::dot(ski_.velocity,ramp.direction);
            const bool launch=rode_ramp && at.z>=ramp.length;
            if(!launch && (at.z>=ramp.length || (!rode_ramp && (at.z>2.f || next.y>height+.5f))))continue;
            next.y=height+.23f+std::max(0.f,at.z-ramp.length)*ramp.slope(ramp.length);
            ski_.velocity.y=approach*ramp.slope(at.z)+(launch?std::max(0.f,ski_.trim)*.9f:deck.vertical_speed);
            ski_.pitch+=.15f*(std::atan(ramp.slope(at.z))-ski_.pitch);
            ski_.on_water=false;
            ski_.on_ramp=!launch;
            ski_.crest_rise=0;
            break;
        }
        const auto terrain=land_height(next.x,next.z);
        if(stunt_.kind==Trick::dive && ski_.on_ramp)stunt_={};
        if(stunt_.kind==Trick::dive) {
            if(!stunt_.splash && next.y<=water.height+.13f && ski_.velocity.y<0)stunt_.splash=scene_ticks_;
            if(stunt_.splash) {
                const auto submerged_ticks=scene_ticks_-stunt_.splash;
                const auto down=smooth(float(submerged_ticks)/dive_descent);
                const auto up=smooth((float(submerged_ticks)-dive_descent-dive_hold)/dive_ascent);
                next.y=water.height+.13f-1.96f*down*(1-up);
                if(terrain<water.height-.24f)next.y=std::max(next.y,terrain+.20f);
                ski_.velocity.y=(next.y-ski_.position.y)/dt;
                ski_.submerged=submerged_ticks<dive_duration;
                ski_.on_water=!ski_.submerged;
                if(!ski_.submerged)stunt_={};
            }
        }
        const auto boat=Course::ramps[0].local(next);
        const auto boat_origin=Course::boat_center();
        const auto boat_level=.27f*waves.sample(boat_origin.x,boat_origin.z,seconds()).height;
        const auto boat_dist=boat.z-Course::ramps[0].length-11.f;
        const bool hit_boat=std::abs(boat_dist)<4.0f && std::abs(boat.x)<12.5f &&
            next.y<boat_level+(boat.x>4.5f && boat.x<9.5f?4.7f:2.55f);
        if(hit_boat || (terrain>std::max(water.height+.10f,.12f) && next.y<terrain+.24f) || std::hypot(next.x,next.z)>710) {
            ++recoveries_;reset_ski(waves);return;
        }
    }
    if(!starting && crosses_gate(course_.gates[next_gate_],ski_.position,next))++next_gate_;
    ski_.position=next;
    if((next_gate_==1 || next_gate_==7 || next_gate_==12) && dolphin_.gate!=next_gate_) {
        const auto start=course_.gates[next_gate_-1].center;
        const auto leg=course_.gates[next_gate_].center-start;
        const auto forward=flight::unit(leg);
        const Vec side{forward.z,0,-forward.x};
        const auto offset=next-start;
        if(flight::dot(offset,forward)>=.14f*flight::length(leg) && std::abs(flight::dot(offset,side))<25.f)
            dolphin_={next_gate_,scene_ticks_,std::clamp(speed,13.f,28.f)};
    }
    if(ski_.on_water && speed>3.f && scene_ticks_%10==0) {
        wake_[wake_head_]={ski_.position-forward*1.2f,side,scene_ticks_};
        wake_head_=(wake_head_+1)%unsigned(wake_.size());
    }
}

Input reference_input(const Course& course,const Run& run,bool shortcuts) {
    return bot_input(course,run,0,nullptr,shortcuts);
}

Input bot_input(const Course& course,const Run& run,unsigned seat,const WaveField* shared,bool shortcuts) {
    if(run.finished())return {};
    const auto& ski=run.ski();
    const auto& gate=course.gates[run.next_gate()];
    const Vec side{gate.direction.z,0,-gate.direction.x};
    constexpr std::array line{0.f,-2.8f,2.8f,5.f};
    const auto lane=line[seat%line.size()];
    const bool fast_bypass=run.power()>1.f && !shortcuts;
    const auto beach_gate=Course::ramps[1].gate;
    // Set up on the open-water side before the sandbar, while there's still room to turn.
    const auto offset=fast_bypass && run.next_gate()+1==beach_gate?5.f+lane*.45f:lane;
    auto target=gate.center+gate.direction*8.f+side*offset;
    for(const auto& ramp:Course::ramps)if(ramp.gate==run.next_gate()) {
        const auto p=ramp.local(ski.position);
        const Vec side{ramp.direction.z,0,-ramp.direction.x};
        const auto lineup=lane*.5f;
        const auto past_ramp=p.z>ramp.length+(fast_bypass && ramp.gate==beach_gate?17.f:23.f);
        if(!past_ramp) {
            const auto along=p.z<ramp.length+3?ramp.length+9:ramp.length+25;
            const auto detour=(ramp.gate==3?-24.f:15.f)+lineup;
            const auto align=shortcuts?0.f:detour;
            target=ramp.approach+ramp.direction*along+side*align;
        }
    }
    // A missed gate must be approached from its entrance side.
    const auto along_gate=flight::dot(ski.position-gate.center,gate.direction);
    if(fast_bypass && (along_gate>=0 || (along_gate>-16.f && flight::dot(flight::forward(ski.yaw,0),gate.direction)<0)))
        target=gate.center-gate.direction*23.f+side*lane;
    const auto error=std::remainder(heading(target-ski.position)-ski.yaw,tau);
    const auto ahead=ski.position+ski.velocity*.22f;
    const auto& waves=shared?*shared:run.water();
    const auto next=waves.sample(ahead.x,ahead.z,run.seconds()+.22f);
    const auto landing=waves.sample(ski.position.x,ski.position.z,run.seconds());
    const auto speed=std::hypot(ski.velocity.x,ski.velocity.z);
    const auto trim=ski.on_water && speed>10.f?std::clamp((encounter(next,ski.velocity)-.6f)*.18f,-.2f,.72f):
        !ski.on_water && ski.velocity.y<0?std::clamp(flight::dot({landing.dx,0,landing.dz},flight::forward(ski.yaw,0))*2,-.55f,.55f):0.f;
    constexpr std::array throttle{1.f,.94f,.99f,.89f};
    const auto turn=std::abs(error);
    const auto turn_limit=.7f/std::max(1.f,run.power());
    const auto brake_limit=.84f/std::max(1.f,run.power());
    return {std::clamp(error*2.8f,-1.f,1.f),turn<turn_limit?throttle[seat%throttle.size()]:.45f,turn>brake_limit,false,trim,false};
}

ChasePose ChaseCamera::update(const Ski& ski,float water_height,float elapsed) {
    if(!initialized_) {pose_={ski.yaw,ski.position.y,driving_pitch};initialized_=true;}
    const auto seconds=std::clamp(elapsed,0.f,.1f);
    const auto blend=[&](float response){return 1-std::exp(-response*seconds);};
    const auto ease=[](float t) {
        t=std::clamp(t,0.f,1.f);
        return t*t*(3-2*t);
    };
    const auto speed=std::hypot(ski.velocity.x,ski.velocity.z);
    const auto yaw_response=std::lerp(1.05f,7.8f,std::clamp(speed/16.f,0.f,1.f));
    pose_.yaw=std::remainder(pose_.yaw+blend(yaw_response)*std::remainder(ski.yaw-pose_.yaw,tau),tau);

    const bool airborne=!ski.on_water && !ski.on_ramp && !ski.submerged;
    const auto chase_height=ski.submerged?water_height:ski.position.y;
    const auto error=chase_height-pose_.height;
    const auto catch_up=2.7f*std::max(0.f,std::abs(error)-.7f);
    const auto vertical_response=airborne?(error>0?2.45f:3.60f):5.8f;
    pose_.height+=blend(vertical_response+catch_up)*error;
    // Let the ski rise and fall inside the frame before the camera follows.
    pose_.height=std::clamp(pose_.height,chase_height-1.7f,chase_height+1.35f);

    const auto high_jump=ease((ski.position.y-water_height-1.35f)/2.3f);
    const auto descent=1-.70f*ease((-ski.velocity.y-.25f)/4.2f);
    const auto tilt=airborne?.13f*high_jump*descent:.035f*std::clamp(ski.pitch,-.4f,.4f);
    const auto target_pitch=driving_pitch+tilt;
    pose_.pitch=std::lerp(pose_.pitch,target_pitch,blend(airborne && target_pitch>pose_.pitch?3.8f:4.8f));
    return pose_;
}

std::optional<DolphinPose> dolphin_pose(const Course& course,const Run& run,const WaveField& waves,float seconds) {
    const auto encounter=run.dolphin();
    if(!encounter.tick)return {};
    const auto age=seconds-float(encounter.tick)/Run::rate;
    if(age<0 || age>3.9f)return {};
    const auto i=encounter.gate;
    const auto start=course.gates[i-1].center,end=course.gates[i].center;
    const auto forward=flight::unit(end-start);
    const Vec side{forward.z,0,-forward.x};
    auto place=start+(end-start)*.14f+forward*(11.5f+age*encounter.speed+.9f*std::sin(age*2.6f))-side*7.9f;
    if(flight::length(place-run.ski().position)>75.f)return {};
    const auto swell=waves.sample(place.x,place.z,seconds).height;
    const auto jump=std::clamp((age-1.0f)/1.62f,0.f,1.f);
    const auto turn=std::clamp((jump-.13f)/.72f,0.f,1.f);
    const auto air=std::max(0.f,std::sin(jump*tau*.5f));
    const auto entry=std::min({age*2.2f,(3.9f-age)*2.1f,1.f});
    place.y=swell+2.9f*air-.27f-(1-entry)*1.25f;
    const auto spray=std::max(0.f,1-std::abs(jump-.09f)*12)+std::max(0.f,1-std::abs(jump-.91f)*12);
    return DolphinPose{place,heading(forward),tau*turn*turn*(3-2*turn)+.63f*air*std::cos(jump*tau*.5f),spray};
}

Grid::Grid(const Course& course,std::span<const Model> models,EventSpeed speed):course_(course) {
    if(models.empty() || models.size()>capacity)throw std::invalid_argument("Invalid watercraft grid size");
    pilots_.reserve(models.size());
    for(unsigned i=0;i<models.size();++i)pilots_.emplace_back(course,models[i],i,speed);
    restart();
}

void Grid::restart() {
    for(auto& run:pilots_)run.restart();
    finish_order_.fill(capacity);
    finishers_=ticks_=0;
    water_={};
}

void Grid::step(std::span<const Input> inputs) {
    if(finished())return;
    ++ticks_;
    for(const auto& rider:pilots_)if(!rider.finished())water_.activate(rider.ski().position,ticks_);
    for(unsigned i=0;i<pilots_.size();++i)if(!pilots_[i].finished()) {
        pilots_[i].step(inputs[i],&water_);
        if(pilots_[i].finished())finish_order_[finishers_++]=i;
    }
}

bool Grid::finished() const {
    return finishers_==pilots_.size() || ticks_>=Run::rate*180;
}

unsigned Grid::position(unsigned seat) const {
    const auto ahead=[&](const Run& a,const Run& b) {
        if(a.next_gate()!=b.next_gate())return a.next_gate()>b.next_gate();
        const auto target=course_.gates[a.next_gate()].center;
        return flight::length(a.ski().position-target)<flight::length(b.ski().position-target);
    };
    for(unsigned i=0;i<finishers_;++i)if(finish_order_[i]==seat)return i+1;
    unsigned rank=finishers_+1;
    for(unsigned i=0;i<pilots_.size();++i)if(i!=seat && !pilots_[i].finished() &&
        (ahead(pilots_[i],pilots_[seat]) || (i<seat && !ahead(pilots_[seat],pilots_[i]))))++rank;
    return rank;
}

std::uint32_t Grid::digest() const {
    std::uint32_t hash=2166136261u;
    const auto mix=[&](auto v){hash=(hash^std::bit_cast<std::uint32_t>(v))*16777619u;};
    mix(ticks_);
    for(auto tick:water_.starts())mix(tick);
    for(const auto& run:pilots_) {
        const auto& ski=run.ski();
        mix(unsigned(run.model()));mix(run.power_);mix(run.next_gate());mix(run.time_ticks());
        mix(ski.position.x);mix(ski.position.y);mix(ski.position.z);
        mix(ski.velocity.x);mix(ski.velocity.y);mix(ski.velocity.z);
        mix(ski.yaw);mix(ski.pitch);mix(ski.roll);mix(ski.trim);mix(ski.crest_rise);
        mix(unsigned(ski.on_water));mix(unsigned(ski.on_ramp));mix(unsigned(ski.submerged));
        mix(unsigned(run.stunt_.kind));mix(run.stunt_.started);mix(run.stunt_.duration);mix(run.stunt_.splash);
        mix(unsigned(run.trick_used_));
        for(const auto& flick:run.flicks_){mix(flick.previous);mix(flick.first);mix(flick.tick);}
    }
    return hash;
}
}
