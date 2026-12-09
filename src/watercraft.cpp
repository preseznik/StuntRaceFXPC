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
bool inside_opening(float x,float y,float half_width,float half_height) {
    x/=half_width;y/=half_height;
    return x*x+y*y<1;
}
struct SwellSet { Vec center; float radius_x,radius_z,dx,dz,wavelength,amplitude,speed; };
constexpr std::array<SwellSet,3> swells{{
    {{-306,0,-11},69,110,.38f,-.925f,37,2.20f,7.8f},
    {{-21,0,219},117,66,-.942f,.336f,41,2.52f,8.2f},
    {{522,0,-12},67,103,-.37f,.929f,35,2.16f,7.5f}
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
    const auto radial=Vec{x-Course::whirlpool.x,0,z-Course::whirlpool.z};
    const auto radius=Course::whirlpool_radius;
    const auto basin=std::max(0.f,1-flight::dot(radial,radial)/(radius*radius));
    wave.height-=1.85f*basin*basin;
    const auto gradient=7.4f*basin/(radius*radius);
    wave.dx+=gradient*radial.x;
    wave.dz+=gradient*radial.z;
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

const std::array<Ramp,3> Course::ramps{{
    {{-104,0,-206},flight::unit({-131,0,35}),5.2f,14.f,3.8f,3},
    {{-137,0,198},flight::unit({96,0,27}),4.9f,13.f,3.45f,9},
    {{374,0,91},flight::unit({1,0,-.045f}),17.f,19.f,5.6f,arch_gate}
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
std::optional<float> Ramp::landing(Vec from,Vec to,float previous_deck,float deck) const {
    const auto prior=local(from),at=local(to);
    const auto above=prior.y-previous_deck-height(prior.z)-.23f;
    const auto below=at.y-deck-height(at.z)-.23f;
    if(above<0 || below>=0)return {};
    const auto time=above/(above-below);
    const auto across=std::lerp(prior.x,at.x,time),along=std::lerp(prior.z,at.z,time);
    if(std::abs(across)>width*.5f || along<0 || along>length)return {};
    return time;
}
Vec Course::boat_center() {
    return ramps[0].lip()+ramps[0].direction*11.f;
}
Vec Course::arch_center() {
    return ramps[2].lip()+ramps[2].direction*17.f+Vec{0,8.6f,0};
}
Vec Course::arch_local(Vec point) {
    return ramps[2].local(point)-ramps[2].local(arch_center());
}
bool Course::in_arch(Vec point) {
    const auto p=arch_local(point);
    return inside_opening(p.x,p.y,arch_half_width,arch_half_height);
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
    const auto start_direction=flight::unit(Vec{188,0,-235}-start);
    const auto line=start+start_direction*11.f;
    const std::array<Vec,gate_count> points{{{188,0,-235},{72,0,-235},{-63,0,-217},{-194,0,-182},
        {-275,0,-133},{-311,0,-24},{-303,0,83},{-239,0,162},{-141,0,197},{-45,0,224},
        {69,0,202},{173,0,153},{245,0,102},{317,0,94},arch_center(),{523,0,61},
        {532,0,-90},{467,0,-201},{357,0,-236},line}};
    for(unsigned i=0;i<points.size();++i) {
        const auto previous=points[(i+gate_count-1)%gate_count];
        const auto inbound=flight::unit(points[i]-previous);
        const auto normal=flight::unit(inbound+flight::unit(points[(i+1)%gate_count]-points[i]));
        gates[i]={points[i],normal,i==8 || i==whirlpool_gate?13.f:17.f};
    }
    gates[arch_gate]={arch_center(),ramps[2].direction,arch_half_width,arch_half_height};
    gates[finish_gate]={line,start_direction,17.f};
}

bool crosses_gate(const Gate& gate,Vec from,Vec to) {
    const auto a=flight::dot(from-gate.center,gate.direction),b=flight::dot(to-gate.center,gate.direction);
    if(a>=0 || b<0)return false;
    const Vec side{gate.direction.z,0,-gate.direction.x};
    const auto crossing=from+(to-from)*(-a/(b-a));
    const auto offset=crossing-gate.center;
    const auto across=flight::dot(offset,side);
    if(gate.half_height>0)return inside_opening(across,offset.y,gate.half_width,gate.half_height);
    return std::abs(across)<=gate.half_width-.8f;
}

void Run::reset_ski(const WaveField& water) {
    missed_gate_=false;
    const auto previous=(next_gate_+Course::gate_count-1)%Course::gate_count;
    const auto& gate=course_.gates[previous];
    auto spawn=started_?gate.center+gate.direction*(previous==Course::arch_gate?16.f:3.f):Course::start;
    if(!started_ && lane_) {
        const auto forward=course_.start_finish().direction;
        const Vec side{forward.z,0,-forward.x};
        spawn=spawn+side*(lane_%2?4.f:-4.f)-forward*(lane_==3?5.f:1.f);
    }
    spawn.y=water.sample(spawn.x,spawn.z,seconds()).height+.16f;
    ski_={spawn,{},heading(started_?course_.gates[next_gate_].center-spawn:course_.start_finish().direction)};
    wake_.fill({});
    wake_head_=0;
    flicks_={};stunt_={};jump_={};swim_ticks_=0;
    handstand_flick_={};handstand_ticks_=stranded_ticks_=blink_ticks_=0;
    handstand_air_ticks_=handstand_turn_ticks_=0;handstand_pose_=handstand_lean_=0;
    rock_direction_=0;
    punch_side_=0;
}

void Run::restart() {
    countdown_=countdown_ticks;
    started_=false;
    next_gate_=recoveries_=scene_ticks_=0;
    time_=0;lap_timer_={};
    lap_score_start_=last_lap_score_=best_lap_score_=0;
    score_=last_score_=last_chain_=score_until_=wipeouts_=0;
    previous_side_action_=0;punch_start_=0;
    water_={};dolphin_={};reset_ski(water_);
}

float Run::punch_pose() const {
    const auto age=scene_ticks_-punch_start_;
    if(!punch_side_ || age>=punch_length)return 0;
    const auto reach=age<=punch_contact?float(age)/punch_contact:
        float(punch_length-age)/(punch_length-punch_contact);
    return punch_side_*reach;
}

void Run::read_trick(Input input,Wave water,bool airborne) {
    const auto clearance=ski_.position.y-water.height;
    const bool ready=input.tricks && airborne && stunt_.kind!=Trick::dive && clearance>.30f;
    const auto flick=[&](float value,Flick& state,bool enabled) {
        const int direction=value>.78f?1:value<-.78f?-1:0;
        const bool edge=direction && direction!=state.previous;
        state.previous=direction;
        if(!enabled || scene_ticks_-state.tick>flick_window)state.first=0;
        if(!enabled || !edge)return 0;
        const auto first=state.first;
        if(first==-direction){state.first=0;return first;}
        state={direction,direction,scene_ticks_};
        return 0;
    };
    const auto vertical=flick(input.trim,flicks_[0],ready),horizontal=flick(input.steer,flicks_[1],ready);
    const auto surface_trim=input.trim!=0?input.trim:float(input.handstand_direction);
    const auto surface_gesture=flick(surface_trim,handstand_flick_,input.tricks && !countdown_ &&
        ski_.on_water && !ski_.on_ramp && !ski_.on_land && !ski_.submerged);
    // A circular stick gives up forward travel as it moves toward full steering lock.
    const auto turn=std::abs(input.steer);
    const bool holding=surface_trim<-.65f || (turn>.35f && surface_trim<-.30f) || turn>=.95f;
    if(surface_gesture>0 && !handstand_ticks_) {
        handstand_ticks_=1;
        handstand_turn_ticks_=handstand_air_ticks_=0;
    }
    else if(handstand_ticks_ && !holding)finish_handstand();
    else if(handstand_ticks_)++handstand_ticks_;
    handstand_pose_=std::clamp(handstand_pose_+(handstand_ticks_?1.f:-1.f)*dt/.29f,0.f,1.f);
    if(vertical || horizontal) {
        const auto kind=vertical<0?Trick::backflip:vertical>0?Trick::dive:
            horizontal<0?Trick::roll_right:Trick::roll_left;
        if(stunt_.kind==Trick::none)begin_trick(kind);
        else stunt_.queued=kind;
    }

    if(!airborne || stunt_.kind==Trick::none || stunt_.kind==Trick::dive)return;
    const auto held=stunt_.kind==Trick::backflip?input.trim>.78f:
        stunt_.kind==Trick::roll_right?input.steer>.78f:input.steer<-.78f;
    if(stunt_.angle>=stunt_.end_angle) {
        if(!held || stunt_.queued!=Trick::none) { begin_trick(stunt_.queued);return; }
        stunt_.end_angle+=tau;
    }
    const auto age=float(scene_ticks_-stunt_.started)/rate;
    const auto windup=std::lerp(.48f,1.f,std::min(age/.18f,1.f));
    const auto settle=held && stunt_.queued==Trick::none?1.f:
        std::lerp(.68f,1.f,std::min(stunt_.end_angle-stunt_.angle,1.f));
    const auto speed=windup*settle*tau/(.92f*rate);
    const auto next=std::min(stunt_.angle+speed,stunt_.end_angle);
    jump_.rotation+=next-stunt_.angle;
    stunt_.angle=next;
    if(next>=stunt_.end_angle && (!held || stunt_.queued!=Trick::none))
        begin_trick(stunt_.queued);
}

void Run::finish_handstand() {
    if(!handstand_ticks_)return;
    if(handstand_ticks_>=rate/4) {
        last_score_=handstand_points();
        last_chain_=1;
        score_+=last_score_;
        score_until_=scene_ticks_+3*rate;
    }
    handstand_ticks_=0;
}

void Run::begin_trick(Trick kind) {
    stunt_={kind,Trick::none,scene_ticks_,0,0,tau};
    if(kind!=Trick::none)++jump_.skills;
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
    const auto angle=stunt_.angle;
    const auto tuck=.45f*std::abs(std::sin(angle*.5f));
    if(stunt_.kind==Trick::backflip)return {stunt_.kind,angle,0,tuck};
    return {stunt_.kind,0,stunt_.kind==Trick::roll_left?angle:-angle,tuck};
}

void Run::land_jump(float surface_pitch,float surface_roll,const WaveField& waves,bool can_swim) {
    if(jump_.skills) {
        const auto pose=trick_pose();
        const auto pitch=std::abs(std::remainder(ski_.pitch+pose.pitch-surface_pitch,tau));
        const auto roll=std::abs(std::remainder(ski_.roll+pose.roll-surface_roll,tau));
        if(pitch>1.02f || roll>1.08f) {
            if(can_swim)wipeout(waves);
            jump_={};stunt_={};
            return;
        }
        last_chain_=jump_.skills;
        const auto base=12*jump_.height+2.5f*jump_.distance+45*jump_.rotation/tau;
        last_score_=unsigned(std::max(1.f,std::round(base*(1.f+.5f*(last_chain_-1)))));
        score_+=last_score_;
        score_until_=scene_ticks_+3*rate;
    }
    jump_={};stunt_={};
}

void Run::wipeout(const WaveField& waves) {
    ++wipeouts_;
    swim_ticks_=1;
    const auto forward=flight::forward(ski_.yaw,0);
    const Vec side{forward.z,0,-forward.x};
    swimmer_=ski_.position-forward*3.4f-side*2.7f;
    swimmer_.y=waves.sample(swimmer_.x,swimmer_.z,seconds()).height;
    swim_yaw_=ski_.yaw;
    ski_.velocity={ski_.velocity.x*.18f,0,ski_.velocity.z*.18f};
    ski_.pitch=ski_.roll=ski_.trim=0;
    ski_.on_water=true;ski_.on_ramp=ski_.submerged=ski_.on_land=false;
    jump_={};stunt_={};flicks_={};
    handstand_flick_={};handstand_ticks_=handstand_turn_ticks_=handstand_air_ticks_=0;
    handstand_pose_=handstand_lean_=0;
    punch_side_=0;
    score_until_=0;
}

void Run::swim(Input input,const WaveField& waves) {
    if(++swim_ticks_>swim_limit) { reset_ski(waves);return; }
    ski_.velocity=ski_.velocity*(1-2.f*dt);
    ski_.position=ski_.position+ski_.velocity*dt;
    ski_.position.y=waves.sample(ski_.position.x,ski_.position.z,seconds()).height+.16f;
    swim_yaw_=std::remainder(swim_yaw_+std::clamp(input.steer,-1.f,1.f)*2.65f*dt,tau);
    const auto pace=4.2f*std::clamp(input.throttle,0.f,1.f)-(input.brake?1.4f:0.f);
    swimmer_=swimmer_+flight::forward(swim_yaw_,0)*(pace*dt);
    swimmer_.y=waves.sample(swimmer_.x,swimmer_.z,seconds()).height;
    if(std::hypot(swimmer_.x-ski_.position.x,swimmer_.z-ski_.position.z)<1.50f) {
        swim_ticks_=0;
        ski_.velocity={};
    }
}

Ski Run::camera_ski() const {
    if(!swim_ticks_)return ski_;
    return {swimmer_,{},swim_yaw_};
}

bool Run::missed_checkpoint() const {
    if(!missed_gate_ || finished())return false;
    const auto& gate=started_?course_.gates[next_gate_]:course_.start_finish();
    return std::hypot(ski_.position.x-gate.center.x,ski_.position.z-gate.center.z)>55.f;
}

void Run::step(Input input,const WaveField* shared) {
    if(finished())return;
    ++scene_ticks_;
    const auto punch=input.side_action!=previous_side_action_?input.side_action:0;
    previous_side_action_=input.side_action;
    if(!shared)water_.activate(ski_.position,scene_ticks_);
    const auto& waves=shared?*shared:water_;
    const bool starting=countdown_!=0;
    if(starting)--countdown_;
    else {
        ++time_;
        if(blink_ticks_)--blink_ticks_;
        if(swim_ticks_) { swim(input,waves);return; }
        if(input.recover){++recoveries_;reset_ski(waves);return;}
        if(stranded_ticks_) {
            if(--stranded_ticks_==0) {
                ++recoveries_;reset_ski(waves);blink_ticks_=rate*3/2;
            }
            return;
        }
    }

    const float throttle=starting?0:std::clamp(input.throttle,0.f,1.f);
    const bool brake=!starting && input.brake,stand=model_==Model::switchback;
    const auto speed=std::hypot(ski_.velocity.x,ski_.velocity.z);
    const auto current_water=waves.sample(ski_.position.x,ski_.position.z,seconds());
    const bool was_on_land=ski_.on_land;
    const bool airborne=!starting && !ski_.on_water && !ski_.on_ramp && !ski_.submerged && !was_on_land;
    read_trick(input,current_water,airborne);
    if(punch && !starting && ski_.on_water && !handstand_ticks_ && handstand_pose_<.1f &&
        scene_ticks_>=punch_start_+punch_cooldown) {
        punch_start_=scene_ticks_;
        punch_side_=punch;
    }
    const bool rolling=stunt_.kind==Trick::roll_left || stunt_.kind==Trick::roll_right;
    const float steer=starting || rolling?0:std::clamp(input.steer,-1.f,1.f);
    handstand_lean_+=(float(handstand_ticks_!=0)*steer-handstand_lean_)*(10.f*dt);
    if(handstand_ticks_) {
        handstand_turn_ticks_=std::abs(steer)>=.95f?handstand_turn_ticks_+1:0;
        if(ski_.on_water) {
            handstand_launch_y_=ski_.position.y;
            handstand_air_ticks_=0;
        }
    }
    const float trim=starting || stunt_.kind==Trick::backflip || handstand_ticks_?0:std::clamp(input.trim,-1.f,1.f);
    const auto grip=was_on_land?.24f:ski_.on_water || ski_.on_ramp?1.f:ski_.submerged?.43f:.14f;
    const auto yaw_rate=grip*std::lerp(.42f,(brake?1.83f:1.55f)*(stand?1.12f:1.f),std::min(speed/5.5f,1.f));
    ski_.yaw=std::remainder(ski_.yaw+steer*yaw_rate*(handstand_ticks_?.72f:1.f)*dt,tau);
    const auto forward=flight::forward(ski_.yaw,0);
    const Vec side{forward.z,0,-forward.x};
    if(was_on_land) {
        const auto rock=input.trim!=0?input.trim:float(input.handstand_direction);
        const int direction=rock>.65f?1:rock<-.65f?-1:0;
        if(direction && direction!=rock_direction_) {
            if(rock_direction_)
                ski_.velocity=ski_.velocity+forward*std::clamp(3.8f-flight::dot(ski_.velocity,forward),0.f,1.5f);
            rock_direction_=direction;
        }
    }else rock_direction_=0;
    const auto forward_speed=flight::dot(ski_.velocity,forward),slide=flight::dot(ski_.velocity,side);
    const auto drive=was_on_land?0.f:throttle*std::max(0.f,(stand?9.25f:8.6f)*power_-(stand?.225f:.185f)*forward_speed);
    const auto drag=forward_speed*(brake?.92f:ski_.submerged?.35f:.145f);
    ski_.velocity=ski_.velocity+(forward*((drive-drag)*grip)+side*(-slide*3.35f*grip))*dt;
    const auto whirl=ski_.position-Course::whirlpool;
    const auto swirl_distance=std::hypot(whirl.x,whirl.z);
    if(ski_.on_water && swirl_distance<Course::whirlpool_radius && swirl_distance>0) {
        const auto strength=1-swirl_distance/Course::whirlpool_radius;
        const Vec inward{-whirl.x/swirl_distance,0,-whirl.z/swirl_distance};
        const Vec orbit{-inward.z,0,inward.x};
        ski_.velocity=ski_.velocity+(inward*18+orbit*13-ski_.velocity*.48f)*(strength*dt);
    }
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
    const auto lift_sum=ski_.submerged || was_on_land?0.f:lift(front,ski_.position.y+bow*ski_.pitch)+lift(rear,ski_.position.y-bow*ski_.pitch)+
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
    ski_.on_ramp=ski_.on_land=false;
    std::optional<Vec> landing_slope;
    bool ramp_contact=false;
    const auto water=waves.sample(next.x,next.z,seconds());
    if(!starting) {
        for(const auto& ramp:Course::ramps) {
            const auto prior=ramp.local(ski_.position),at=ramp.local(next);
            if((std::abs(at.x)>ramp.width*.5f && std::abs(prior.x)>ramp.width*.5f && at.x*prior.x>0) ||
               std::max(prior.z,at.z)<0 || std::min(prior.z,at.z)>ramp.length)continue;
            const auto deck=waves.sample(ramp.approach.x,ramp.approach.z,seconds());
            const bool arch_ramp=ramp.gate==Course::arch_gate;
            const auto entrance=arch_ramp?5.f:2.f, clearance=arch_ramp?2.1f:.5f;
            const bool gliding_into_entrance=at.z<=entrance && at.z>=prior.z && ski_.velocity.y> -2.f;
            if(airborne && ski_.velocity.y<0 && !gliding_into_entrance) {
                const auto impact=ramp.landing(ski_.position,next,deck.height-deck.vertical_speed*dt,deck.height);
                if(impact) {
                    const auto hit=ski_.position+(next-ski_.position)*(*impact);
                    landing_slope=ramp.direction*ramp.slope(ramp.local(hit).z);
                    const auto normal=flight::unit(Vec{0,1,0}-*landing_slope);
                    const auto relative=ski_.velocity-Vec{0,deck.vertical_speed,0};
                    const auto inward=flight::dot(relative,normal);
                    ski_.velocity=ski_.velocity+normal*(std::max(1.7f,-inward*.4f)-inward);
                    next=hit+normal*.025f+ski_.velocity*(dt*(1-*impact));
                    ski_.on_water=false;
                    ski_.crest_rise=0;
                    ramp_contact=true;
                    break;
                }
            }
            if(std::abs(at.x)>ramp.width*.5f || at.z<0 || prior.z>ramp.length || at.z<prior.z)continue;
            const auto height=ramp.height(at.z)+deck.height;
            const auto approach=flight::dot(ski_.velocity,ramp.direction);
            const bool launch=rode_ramp && at.z>=ramp.length;
            if(!launch && (at.z>=ramp.length || (!rode_ramp && (at.z>entrance || next.y>height+clearance))))continue;
            next.y=height+.23f+std::max(0.f,at.z-ramp.length)*ramp.slope(ramp.length);
            ski_.velocity.y=approach*ramp.slope(at.z)+(launch?std::max(0.f,ski_.trim)*.9f:deck.vertical_speed);
            ski_.pitch+=.15f*(std::atan(ramp.slope(at.z))-ski_.pitch);
            ski_.on_water=false;
            ski_.on_ramp=!launch;
            ski_.crest_rise=0;
            ramp_contact=true;
            break;
        }
        const auto terrain=land_height(next.x,next.z);
        const bool land_contact=!ramp_contact && terrain>std::max(water.height+.10f,.12f) &&
            next.y<=terrain+(was_on_land?.36f:.24f);
        if(land_contact) {
            constexpr float sample=1.f;
            const Vec grade{(land_height(next.x+sample,next.z)-land_height(next.x-sample,next.z))/(2*sample),0,
                            (land_height(next.x,next.z+sample)-land_height(next.x,next.z-sample))/(2*sample)};
            landing_slope=grade;
            ski_.on_water=ski_.submerged=false;ski_.on_land=true;ski_.crest_rise=0;
            next.y=terrain+.24f;
            if(flight::length(grade)>.48f) {
                ski_.position=next;
                ski_.velocity={};
                jump_={};stunt_={};handstand_ticks_=0;handstand_pose_=0;
                stranded_ticks_=stranded_limit;
                return;
            }
            auto slide_velocity=Vec{ski_.velocity.x,0,ski_.velocity.z};
            slide_velocity=slide_velocity*(1-dt*(brake?2.3f:.97f))-grade*(9.81f*dt);
            ski_.velocity=slide_velocity+Vec{0,flight::dot(grade,slide_velocity),0};
            ski_.pitch+=(std::atan(flight::dot(grade,forward))-ski_.pitch)*6*dt;
            ski_.roll+=(std::atan(flight::dot(grade,side))-ski_.roll)*6*dt;
            finish_handstand();
        }
        if(stunt_.kind==Trick::dive && (ramp_contact || land_contact))stunt_={};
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
                if(!ski_.submerged)land_jump(ski_.pitch,ski_.roll,waves);
            }
        }
        const auto boat=Course::ramps[0].local(next);
        const auto boat_origin=Course::boat_center();
        const auto boat_level=.27f*waves.sample(boat_origin.x,boat_origin.z,seconds()).height;
        const auto boat_dist=boat.z-Course::ramps[0].length-11.f;
        const bool hit_boat=std::abs(boat_dist)<4.0f && std::abs(boat.x)<12.5f &&
            next.y<boat_level+(boat.x>4.5f && boat.x<9.5f?4.7f:2.55f);
        if(hit_boat || std::hypot(next.x,next.z)>710) {
            ++recoveries_;reset_ski(waves);return;
        }
        const auto arch=Course::arch_local(next);
        const bool hit_arch=std::abs(arch.z)<3.8f && std::abs(arch.x)<15.f && arch.y<12.f && !Course::in_arch(next);
        if(hit_arch || (swirl_distance<9.f && next.y<water.height+.85f)) {
            ski_.position=ski_.position-srf::flight::forward(ski_.yaw,0)*2.6f;
            wipeout(waves);return;
        }
        if(handstand_ticks_) {
            handstand_air_ticks_=ski_.on_water?0:handstand_air_ticks_+1;
            const bool big_jump=handstand_air_ticks_>=rate/8 && next.y-handstand_launch_y_>=.9f &&
                next.y-water.height>=handstand_jump_limit;
            if(handstand_ticks_>=handstand_limit || ramp_contact || big_jump || handstand_turn_ticks_>=rate/4) {
                ski_.position=next;
                wipeout(waves);return;
            }
        }
    }
    if(airborne || (!ski_.on_water && !ski_.on_ramp && !ski_.submerged && !ski_.on_land)) {
        jump_.height=std::max(jump_.height,std::max(0.f,next.y-water.height));
        jump_.distance+=std::hypot(next.x-ski_.position.x,next.z-ski_.position.z);
    }
    const auto& gate=started_?course_.gates[next_gate_]:course_.start_finish();
    const bool crossed=!starting && crosses_gate(gate,ski_.position,next);
    if(!starting && !crossed && flight::passed_checkpoint_plane(ski_.position,next,gate.center,gate.direction))
        missed_gate_=true;
    ski_.position=next;
    if(airborne && (landing_slope || ski_.on_water || ski_.on_ramp) && stunt_.kind!=Trick::dive) {
        const auto landing_pitch=landing_slope?flight::dot(*landing_slope,forward):slope;
        const auto landing_roll=landing_slope?flight::dot(*landing_slope,side):(right.height-left.height)/(2*beam);
        land_jump(std::atan(landing_pitch),std::atan(landing_roll),waves,!ski_.on_land);
        if(swim_ticks_)return;
    }
    if(crossed) {
        missed_gate_=false;
        if(!started_) {
            started_=true;
            lap_timer_.start(time_ticks());
            lap_score_start_=score_;
        }
        else if(++next_gate_==Course::gate_count) {
            lap_timer_.finish(time_ticks());
            last_lap_score_=lap_score();
            best_lap_score_=std::max(best_lap_score_,last_lap_score_);
            lap_score_start_=score_;
            if(!finished()) { next_gate_=0;dolphin_={}; }
        }
    }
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
    if(run.swim_ticks()) {
        const auto error=std::remainder(heading(ski.position-run.swimmer())-run.swim_yaw(),tau);
        return {std::clamp(error*1.6f,-1.f,1.f),std::abs(error)<.7f?1.f:0.f};
    }
    const auto& gate=run.started()?course.gates[run.next_gate()]:course.start_finish();
    const Vec side{gate.direction.z,0,-gate.direction.x};
    constexpr std::array line{0.f,-2.8f,2.8f,5.f};
    const auto lane=line[seat%line.size()];
    const bool fast_bypass=!shortcuts;
    const auto beach_gate=Course::ramps[1].gate;
    // Set up on the open-water side before the sandbar, while there's still room to turn.
    const auto offset=fast_bypass && run.next_gate()+1==beach_gate?5.f+lane*.45f:lane;
    auto target=gate.center+gate.direction*8.f+side*offset;
    for(const auto& ramp:Course::ramps)if(ramp.gate==run.next_gate()) {
        const auto p=ramp.local(ski.position);
        const Vec side{ramp.direction.z,0,-ramp.direction.x};
        if(ramp.gate==Course::arch_gate) {
            const auto across=lane*.27f;
            const auto along=p.z>ramp.length+18.f?-26.f:p.z+std::lerp(11.f,20.f,std::clamp(p.z/25.f,0.f,1.f));
            target=ramp.approach+ramp.direction*along+side*across;
            break;
        }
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
    if(run.next_gate()!=Course::arch_gate && (along_gate>=0 || (along_gate>-16.f && flight::dot(flight::forward(ski.yaw,0),gate.direction)<0)))
        target=gate.center-gate.direction*23.f+side*lane;
    const auto error=std::remainder(heading(target-ski.position)-ski.yaw,tau);
    const auto ahead=ski.position+ski.velocity*.22f;
    const auto& waves=shared?*shared:run.water();
    const auto next=waves.sample(ahead.x,ahead.z,run.seconds()+.22f);
    const auto landing=waves.sample(ski.position.x,ski.position.z,run.seconds());
    const auto speed=std::hypot(ski.velocity.x,ski.velocity.z);
    const auto trim=ski.on_water && run.next_gate()==Course::arch_gate?-.62f:
        ski.on_water && speed>10.f?std::clamp((encounter(next,ski.velocity)-.6f)*.18f,-.2f,.72f):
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

    const bool airborne=!ski.on_water && !ski.on_ramp && !ski.submerged && !ski.on_land;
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

Grid::Grid(const Course& course,std::span<const Model> models,EventSpeed speed,unsigned race_laps):course_(course) {
    if(models.empty() || models.size()>capacity)throw std::invalid_argument("Invalid watercraft grid size");
    pilots_.reserve(models.size());
    for(unsigned i=0;i<models.size();++i)
        pilots_.emplace_back(course,models[i],i,speed,models.size()>1?race_laps:Run::unlimited_laps);
    restart();
}

void Grid::resume_for_finish_camera(unsigned seat) {
    auto& run=pilots_[seat];
    if(run.finished())run.next_gate_=0;
    run.lap_timer_={};
    run.missed_gate_=false;
}

void Grid::coast_finish(unsigned seat) {
    auto& run=pilots_[seat];
    ++ticks_;
    water_.activate(run.ski().position,ticks_);
    run.step(bot_input(course_,run,seat,&water_),&water_);
    if(run.finished())resume_for_finish_camera(seat);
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
    resolve_punches();
}

void Grid::resolve_punches() {
    std::array<bool,capacity> hit{};
    for(unsigned seat=0;seat<pilots_.size();++seat) {
        const auto& rider=pilots_[seat];
        if(!rider.punch_side_ || rider.finished() || !rider.ski_.on_water ||
            rider.scene_ticks_!=rider.punch_start_+Run::punch_contact)continue;
        const auto nose=flight::forward(rider.ski_.yaw,0);
        const Vec side{nose.z,0,-nose.x};
        unsigned target=capacity;
        float nearest=3.f;
        for(unsigned other=0;other<pilots_.size();++other) {
            const auto& rival=pilots_[other];
            if(other==seat || rival.finished() || rival.swim_ticks_ || rival.blink_ticks_ || !rival.ski_.on_water)continue;
            const auto offset=rival.ski_.position-rider.ski_.position;
            const auto across=dot(offset,side)*rider.punch_side_;
            if(across<.65f || across>2.25f || std::abs(dot(offset,nose))>1.3f || std::abs(offset.y)>1.2f)continue;
            const auto distance=flight::length(offset);
            if(distance<nearest) {nearest=distance;target=other;}
        }
        if(target==capacity)continue;
        // Same roll on every LAN peer, including a peer replaying the input history.
        auto roll=(ticks_+seat*0x9e3779b9u+target*0x85ebca6bu)*0x45d9f3bu;
        roll=((roll>>16)^roll)*0x45d9f3bu;
        hit[target]|=((roll>>16)^roll)%4==0;
    }
    for(unsigned seat=0;seat<pilots_.size();++seat)if(hit[seat])pilots_[seat].wipeout(water_);
}

bool Grid::finished() const {
    const auto& leader=pilots_.front();
    return !leader.time_trial() && (finishers_==pilots_.size() || ticks_>=Run::rate*100*leader.laps());
}

unsigned Grid::position(unsigned seat) const {
    const auto ahead=[&](const Run& a,const Run& b) {
        if(a.started()!=b.started())return a.started();
        if(a.lap()!=b.lap())return a.lap()>b.lap();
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
        mix(unsigned(run.model()));mix(run.power_);mix(run.next_gate());mix(unsigned(run.time_ticks()));
        mix(run.lap_timer_.completed());mix(unsigned(run.started_));mix(unsigned(run.missed_gate_));
        mix(ski.position.x);mix(ski.position.y);mix(ski.position.z);
        mix(ski.velocity.x);mix(ski.velocity.y);mix(ski.velocity.z);
        mix(ski.yaw);mix(ski.pitch);mix(ski.roll);mix(ski.trim);mix(ski.crest_rise);
        mix(unsigned(ski.on_water));mix(unsigned(ski.on_ramp));mix(unsigned(ski.submerged));mix(unsigned(ski.on_land));
        mix(unsigned(run.stunt_.kind));mix(unsigned(run.stunt_.queued));mix(run.stunt_.started);mix(run.stunt_.splash);
        mix(run.stunt_.angle);mix(run.stunt_.end_angle);
        mix(run.jump_.height);mix(run.jump_.distance);mix(run.jump_.rotation);mix(run.jump_.skills);
        mix(run.score_);mix(run.wipeouts_);mix(run.swim_ticks_);
        mix(run.punch_side_);mix(run.punch_start_);mix(run.previous_side_action_);
        mix(run.stranded_ticks_);mix(run.blink_ticks_);mix(run.handstand_ticks_);
        mix(run.handstand_air_ticks_);mix(run.handstand_turn_ticks_);mix(run.handstand_launch_y_);
        mix(run.rock_direction_);
        mix(run.handstand_flick_.previous);mix(run.handstand_flick_.first);mix(run.handstand_flick_.tick);
        if(run.swim_ticks_) {
            mix(run.swimmer_.x);mix(run.swimmer_.y);mix(run.swimmer_.z);mix(run.swim_yaw_);
        }
        for(const auto& flick:run.flicks_){mix(flick.previous);mix(flick.first);mix(flick.tick);}
    }
    return hash;
}
}
