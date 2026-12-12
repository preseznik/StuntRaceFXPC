#include "srf/flight.hpp"
#include <algorithm>
#include <bit>
#include <cmath>
#include <limits>
#include <numbers>
#include <stdexcept>

namespace srf::flight {
namespace {
constexpr float pi=std::numbers::pi_v<float>;
constexpr float dt=1.f/Run::rate;
constexpr float cruise=106.f;
constexpr unsigned roll_ticks=Run::rate*4/5,loop_ticks=Run::rate*12/5,level_ticks=Run::rate*9/20;
constexpr auto entrance=Course::entrance,outlet=Course::outlet;
const Vec bore_axis=outlet-entrance;
float bore_radius(float t,float angle) {
    const auto irregularity=std::clamp(std::min(t,1-t)*12.f,0.f,1.f);
    return Course::tunnel_radius+irregularity*(10*std::sin(3*angle+3.1f*t)+7*std::cos(5*angle-7*t)
        +5*std::sin(t*16+angle));
}
float yaw_to(Vec d) { return std::atan2(d.x,d.z); }
float pitch_to(Vec d) { return std::atan2(d.y,std::hypot(d.x,d.z)); }

float sphere_hit(Vec offset,Vec movement,float radius) {
    const auto c=dot(offset,offset)-radius*radius;
    if(c<=0)return 0;
    const auto a=dot(movement,movement), b=dot(offset,movement);
    const auto discriminant=b*b-a*c;
    if(a<=0 || b>=0 || discriminant<0)return 2;
    const auto t=(-b-std::sqrt(discriminant))/a;
    return t<=1?t:2;
}
}

float length(Vec v) { return std::sqrt(dot(v,v)); }
Vec unit(Vec v) { return v*(1.f/std::max(length(v),.00001f)); }
Vec forward(float yaw,float pitch) {
    const auto flat=std::cos(pitch);
    return {flat*std::sin(yaw),std::sin(pitch),flat*std::cos(yaw)};
}
bool passed_checkpoint_plane(Vec from,Vec to,Vec center,Vec direction) {
    return dot(from-center,direction)<0 && dot(to-center,direction)>=0;
}

Course::Course() {
    const std::array<Vec,gate_count> positions{{
        {-1170,69,-821},{-812,61,-1018},{-685,76,-1660},{-410,103,-2090},
        {-220,126,-2260},{230,109,-2265},{540,128,-1930},{665,152,-1400},
        {595,168,-651},entrance,tunnel_center(.5f),outlet,
        {423,276,906},{546,228,1210},{947,210,1110},{1150,151,752},
        {928,115,645},{694,373,248},{337,470,284},{-145,587,299},
        {-675,470,478},{-1163,297,184},{-1695,165,-220},{-1875,111,-592},start
    }};
    for(unsigned i=0;i<positions.size();++i) {
        const auto inbound=unit(positions[i]-(i?positions[i-1]:start));
        const auto in_bore=i>=tunnel_in && i<=tunnel_out;
        const auto direction=in_bore?unit(bore_axis):
            i+1<positions.size()?unit(inbound+unit(positions[i+1]-positions[i])):inbound;
        const float radius=in_bore?63.f:i==village_gate || i==lake_gate?68.f:i==summit_gate?114.f:96.f;
        gates[i]={positions[i],direction,radius};
    }
    gates[finish_gate]={start,unit(positions.front()-start),76.f};
    constexpr std::array legs{1u,3u,5u,8u,12u,15u,18u};
    for(unsigned i=0;i<legs.size();++i) {
        const auto gate=legs[i];
        const auto& entry=gates[gate];
        const auto along=unit(gates[gate+1].center-entry.center);
        const auto side=unit(cross(Vec{0,1,0},along));
        boost_pickups[i]={gate,entry.center+along*61.f+side*(i%2?54.f:-54.f)+Vec{0,8,0}};
    }
}

float Course::tunnel_progress(Vec p) const {
    return (p.z-entrance.z)/bore_axis.z;
}

Vec Course::tunnel_center(float t) const {
    const auto bend=std::sin(pi*t);
    return entrance+bore_axis*t+Vec{-114*bend,18*bend,0};
}

Vec Course::tunnel_wall(float t,float angle) const {
    return tunnel_center(t)+Vec{std::cos(angle),std::sin(angle),0}*bore_radius(t,angle);
}

bool Course::inside_tunnel(Vec p,float clearance) const {
    const auto t=tunnel_progress(p);
    if(t<0 || t>1)return false;
    const auto offset=p-tunnel_center(t);
    return std::hypot(offset.x,offset.y)<bore_radius(t,std::atan2(offset.y,offset.x))-clearance;
}

float Course::lake_distance(float x,float z) const {
    return std::hypot((x-lake.x)/lake_radius_x,(z-lake.z)/lake_radius_z);
}

float Course::carrier_half_width(float x) {
    const auto along=std::abs(x-carrier.x);
    if(along>=carrier_half_length)return 0;
    return 77.f*std::clamp((carrier_half_length-along)/49.f,0.f,1.f);
}

float Course::altitude(float x,float z) const {
    return terrain_height(x,z,z>=entrance.z && z<=outlet.z);
}
std::optional<float> Course::water_level(Vec p) const {
    if(lake_distance(p.x,p.z)<1)return lake.y;
    if(altitude(p.x,p.z)<0 && std::abs(p.z-carrier.z)>=carrier_half_width(p.x))return 0.f;
    return {};
}

float Course::terrain_height(float x,float z,bool ridge) const {
    const auto angle=std::atan2(z,x);
    const auto outline=1.f+.09f*std::sin(3*angle+.4f)+.04f*std::cos(7*angle);
    const auto coast=std::hypot(x/1710.f,z/1450.f)/outline;
    float ground=(1.f-coast)*164.f+22.f*std::sin(x*.004f)*std::cos(z*.005f)*(1.f-std::min(coast,1.f));
    const auto rim=std::hypot(x-crater.x,z-crater.z);
    const auto cone=std::clamp((790.f-rim)/615.f,0.f,1.f);
    ground+=370.f*std::pow(cone,1.35f);
    if(rim<175.f)ground-=150.f*(1.f-rim/175.f);
    const auto slope=std::hypot((x-mountain.x)/420.f,(z-mountain.z)/370.f);
    ground+=292.f*std::pow(std::max(0.f,1.f-slope),1.25f);
    const auto ledge=std::hypot((x-816)/128.f,(z-727)/57.f);
    ground+=49.f*std::max(0.f,1.f-ledge);

    const auto basin=lake_distance(x,z);
    const auto basin_edge=std::clamp((basin-.94f)/.22f,0.f,1.f);
    ground=std::lerp(lake.y-19.f+12.f*std::min(basin,1.f),ground,basin_edge);
    // At the two cliff planes the outside grade meets the cave floor. The
    // ridge above it has a separate edge, joined by the portal's rock face.
    const auto t=std::clamp((z-entrance.z)/bore_axis.z,0.f,1.f);
    const auto center=tunnel_center(t);
    const auto side=x-center.x;
    const auto mouth=t<.5f?entrance:outlet;
    const auto grade=std::clamp(1-std::abs(z-mouth.z)/115.f,0.f,1.f)*
        std::clamp((180-std::abs(x-mouth.x))/65.f,0.f,1.f);
    ground=std::lerp(ground,std::min(ground,mouth.y-100.f),grade);
    if(ridge) {
        const auto crest=center.y+163.f+28.f*std::sin(pi*t)-.0032f*side*side;
        ground=std::max(ground,crest);
    }
    return ground;
}

bool Course::blocked(Vec p,float clearance) const {
    return p.y>1100.f || std::hypot(p.x,p.z)>2750.f || solid(p,clearance);
}

bool Course::solid(Vec p,float clearance) const {
    if(p.y<clearance)return true;
    if(p.y<lake.y+clearance && lake_distance(p.x,p.z)<1)return true;
    if(p.y<80+clearance && std::abs(p.x-carrier.x-83)<34+clearance &&
       std::abs(p.z-carrier.z-49)<17+clearance)return true;
    if(p.y<carrier_deck+clearance && std::abs(p.z-carrier.z)<carrier_half_width(p.x))return true;
    return p.y<altitude(p.x,p.z)+clearance && !inside_tunnel(p,clearance);
}

bool crosses_gate(const Gate& gate,Vec from,Vec to,float clearance) {
    const auto a=dot(from-gate.center,gate.direction), b=dot(to-gate.center,gate.direction);
    if(a>=0 || b<0 || clearance>=gate.radius)return false;
    const auto offset=from+(to-from)*(-a/(b-a))-gate.center;
    const auto opening=gate.radius-clearance;
    return dot(offset,offset)<=opening*opening;
}

Run::Run(const Course& course,unsigned seat,unsigned drivers,EventSpeed speed,RunMode mode,unsigned race_laps):
    course_(course),power_(event_power(speed)),mode_(mode),race_laps_(race_laps) {
    const auto& line=course.start_finish();
    const auto right=unit(cross(Vec{0,1,0},line.direction));
    start_=line.center+right*(26.f*(float(seat)-.5f*float(drivers-1)));
    if(mode_==RunMode::dogfight)start_=Course::dogfight_spawns[drivers==2?seat*2:seat];
    restart();
}

void Run::respawn() {
    const auto pos=next_gate_?course_.gates[next_gate_-1].center+course_.gates[next_gate_-1].direction*12.f:start_;
    const auto direction=mode_==RunMode::dogfight?Course::arena-pos:
        next_gate_?course_.gates[next_gate_].center-pos:course_.start_finish().direction;
    craft_={pos,yaw_to(direction),pitch_to(direction),0,cruise*power_,1,false};
    pulses_={};
    impacts_={};
    refill_ticks_=fire_cooldown_=slow_ticks_=surge_ticks_=0;
    missed_gate_=false;
    gestures_={};stunt_={};
    if(mode_==RunMode::dogfight) { health_=max_health;shield_=health_delay_=0; }
}

void Run::restart() {
    next_gate_=recoveries_=0;
    time_=0;
    laps_={};
    countdown_=countdown_ticks;
    paused_=false;
    ticks_=down_ticks_=protected_ticks_=wake_head_=0;
    wake_={};water_impact_.reset();ground_impact_.reset();
    previous_side_action_=0;
    reset_pickups();
    respawn();
    if(mode_!=RunMode::dogfight)approach_grid();
}

void Run::reset_pickups() {
    for(unsigned i=0;i<pickups_.size();++i)pickups_[i]={course_.boost_pickups[i].position};
}

void Run::resume_for_finish_camera() {
    if(finished())next_gate_=0;
    laps_={};
    missed_gate_=false;
}

void Run::approach_grid() {
    const auto t=approach_progress();
    const auto distance=cruise*power_*float(countdown_ticks)/rate;
    const auto path=forward(craft_.yaw,craft_.pitch);
    auto position=start_-path*(distance*(1-t));
    const auto minimum=course_.altitude(position.x,position.z)+Course::hull_radius+4.f;
    position.y+=std::max(0.f,minimum-position.y)*std::min(1.f,(1-t)*7.f);
    craft_.position=position;
}

float Pulse::contact(Vec from,Vec to,Vec movement,float radius) const {
    return sphere_hit(head-from,movement-(to-from),radius);
}
std::array<Pulse,2> wing_pulses(const Craft& craft){
    const auto direction=forward(craft.yaw,craft.pitch);
    const Vec side{std::cos(craft.yaw),0,-std::sin(craft.yaw)};
    const auto right=side*std::cos(craft.bank)+cross(direction,side)*std::sin(craft.bank);
    const auto wing=[&](float sign){
        return Pulse{craft.position+direction*9.f+right*(4.4f*sign),direction,right,Run::pulse_lifetime};
    };
    return {wing(-1.f),wing(1.f)};
}
void Run::fire_volley() {
    for(auto pulse:wing_pulses(craft_)) {
        const auto slot=std::ranges::find(pulses_,0u,&Pulse::ticks_left);
        if(slot==pulses_.end())break;
        *slot=pulse;
    }
    fire_cooldown_=fire_interval;
}

void Run::trace_pulses(std::span<const Target> targets,unsigned seat,std::span<unsigned> hits) {
    for(auto& impact:impacts_)if(impact.ticks_left)--impact.ticks_left;
    for(auto& pulse:pulses_) {
        if(!pulse.ticks_left)continue;
        const auto movement=pulse.travel();
        float contact=2;
        unsigned victim=unsigned(targets.size());
        if(course_.solid(pulse.head,0))contact=0;
        else for(unsigned sample=1;sample<=8;++sample) {
            const auto t=sample/8.f;
            if(!course_.solid(pulse.head+movement*t,0))continue;
            auto lo=t-.125f,hi=t;
            for(unsigned iteration=0;iteration<5;++iteration) {
                const auto mid=(lo+hi)*.5f;
                if(course_.solid(pulse.head+movement*mid,0))hi=mid;else lo=mid;
            }
            contact=lo;
            break;
        }
        for(unsigned i=0;i<targets.size();++i) {
            if(i==seat || !targets[i].active)continue;
            const auto t=pulse.contact(targets[i].from,targets[i].to,movement,14.f);
            if(t<contact){contact=t;victim=i;}
        }
        if(contact<=1) {
            const auto point=pulse.head+movement*contact;
            auto normal=pulse.direction*-1;
            if(victim<targets.size()) {
                ++hits[victim];
                const auto& target=targets[victim];
                normal=unit(point-(target.from+(target.to-target.from)*contact));
            }
            const auto oldest=std::ranges::min_element(impacts_,{},&Impact::ticks_left);
            *oldest={point,normal,impact_lifetime,victim<targets.size()};
            pulse.ticks_left=0;
        }else {
            pulse.head=pulse.head+movement;
            --pulse.ticks_left;
        }
    }
}

void Run::slow_down() {
    if(slow_ticks_)return;
    slow_ticks_=slowdown_ticks;
    craft_.speed*=.68f;
    craft_.boosting=false;
}

void Run::step(Input input) {
    if(move(input))trace_pulses();
}

void Run::attract_pickups() {
    for(unsigned i=0;i<pickups_.size();++i) {
        auto& pickup=pickups_[i];
        if(pickup.collected || next_gate_<=course_.boost_pickups[i].after_gate)continue;
        const auto delta=craft_.position-pickup.position;
        const auto distance=length(delta);
        if(!pickup.pulling && distance>Course::pickup_pull_radius)continue;
        pickup.pulling=true;
        if(distance<=Course::pickup_radius) {
            pickup.collected=true;
            craft_.boost_charge=1.f;
            refill_ticks_=rate;
            continue;
        }
        const auto travel=std::min(distance,(craft_.speed+130.f)*dt);
        pickup.position=pickup.position+delta*(travel/distance);
    }
}

void Run::skim_water() {
    if(ticks_%4!=0 || craft_.speed<45.f || craft_.position.y>100.f)return;
    const auto water=course_.water_level(craft_.position);
    if(!water)return;
    const auto height=craft_.position.y-*water;
    const auto strength=std::clamp(1-height/48.f,0.f,1.f);
    if(strength<=0)return;
    auto place=craft_.position-forward(craft_.yaw,0)*7.f;
    place.y=*water+1.05f;
    wake_[wake_head_]={place,unit(cross(Vec{0,1,0},forward(craft_.yaw,0))),strength,ticks_};
    wake_head_=(wake_head_+1)%unsigned(wake_.size());
}

void Run::go_down(std::optional<float> water) {
    down_ticks_=respawn_delay;
    surge_ticks_=0;
    craft_.boosting=false;
    gestures_={};stunt_={};
    if(std::abs(craft_.pitch)>pi*.5f) {
        const auto direction=forward(craft_.yaw,craft_.pitch);
        craft_.yaw=yaw_to(direction);
        craft_.pitch=pitch_to(direction);
    }
    if(water) {
        craft_.position.y=*water;
        water_impact_=WaterImpact{craft_.position,ticks_};
        craft_.pitch=std::min(craft_.pitch,-.33f);
    }
}

bool Run::missed_checkpoint() const {
    if(!missed_gate_ || finished())return false;
    const auto& gate=course_.gates[next_gate_];
    return length(gate.center-craft_.position)>std::max(135.f,gate.radius*1.9f);
}

float Run::camera_yaw() const {
    if(stunt_.kind!=Maneuver::half_loop_exit)return craft_.yaw;
    const auto progress=float(stunt_.age)/level_ticks;
    return craft_.yaw-pi*(1-progress*progress*(3-2*progress));
}

Vec Run::fly_maneuver(Input input) {
    const auto direct_roll=input.side_action!=previous_side_action_?input.side_action:0;
    previous_side_action_=input.side_action;
    if(!input.maneuver)gestures_={};
    if(stunt_.kind==Maneuver::none && direct_roll) {
        stunt_={Maneuver::barrel_roll,0,craft_.pitch,craft_.bank,float(direct_roll)};
        gestures_={};
    }else if(stunt_.kind==Maneuver::none && input.maneuver) {
        const auto flick=[&](Flick& gesture,float value) {
            const int direction=value>.65f?1:value<-.65f?-1:0;
            const bool edge=direction && direction!=gesture.previous;
            gesture.previous=direction;
            if(!edge)return 0;
            const int previous=gesture.first;
            const bool paired=previous==-direction && ticks_-gesture.tick<=rate*9/20;
            gesture={direction,paired?0:direction,ticks_};
            return paired?direction:0;
        };
        const auto horizontal=flick(gestures_[0],input.turn);
        const auto vertical=flick(gestures_[1],input.climb);
        if(vertical>0 || horizontal) {
            stunt_={vertical>0?Maneuver::loop:Maneuver::barrel_roll,0,craft_.pitch,craft_.bank,float(horizontal)};
            gestures_={};
        }
    }

    switch(stunt_.kind) {
    case Maneuver::barrel_roll: {
        const auto smooth=[](float t){return t*t*(3-2*t);};
        const auto previous=float(stunt_.age)/roll_ticks;
        const auto progress=float(++stunt_.age)/roll_ticks;
        craft_.bank=stunt_.bank*(1-progress)-stunt_.side*2*pi*smooth(progress);
        const Vec side{std::cos(craft_.yaw),0,-std::sin(craft_.yaw)};
        const auto drift=side*(stunt_.side*47.f*(smooth(progress)-smooth(previous)));
        if(stunt_.age==roll_ticks) {
            craft_.bank=0;
            stunt_={};
        }
        return drift;
    }
    case Maneuver::loop: {
        ++stunt_.age;
        craft_.pitch=stunt_.pitch+2*pi*float(stunt_.age)/loop_ticks;
        craft_.bank=stunt_.bank*std::max(0.f,1.f-float(stunt_.age)/20);
        if(stunt_.age==loop_ticks/2 && (!input.maneuver || input.climb<.40f)) {
            craft_.yaw=std::remainder(craft_.yaw+pi,2*pi);
            craft_.pitch=-stunt_.pitch;
            craft_.bank=pi;
            stunt_={Maneuver::half_loop_exit};
        }else if(stunt_.age==loop_ticks) {
            craft_.pitch=stunt_.pitch;
            stunt_={};
        }
        return {};
    }
    case Maneuver::half_loop_exit:
        craft_.bank=pi*(1-float(++stunt_.age)/level_ticks);
        if(stunt_.age==level_ticks)stunt_={};
        return {};
    case Maneuver::none:
        if(input.maneuver)input.turn=input.climb=0;
        const auto turn=std::clamp(input.turn,-1.f,1.f),climb=std::clamp(input.climb,-1.f,1.f);
        craft_.yaw=std::remainder(craft_.yaw+turn*(input.brake?1.52f:1.03f)*dt,2*pi);
        craft_.pitch+=(climb*.66f-craft_.pitch)*(4.f*dt);
        craft_.bank+=(-turn*.77f-craft_.bank)*(5.f*dt);
        return {};
    }
    return {};
}

bool Run::damage(unsigned points) {
    if(down_ticks_ || protected_ticks_)return false;
    const auto absorbed=std::min(shield_,points);
    shield_-=absorbed;
    health_=std::max(0.f,health_-float(points-absorbed));
    health_delay_=3*rate;
    return health_==0;
}

bool Run::move(Input input) {
    if(paused_ || finished())return false;
    ++ticks_;
    const bool dogfight=mode_==RunMode::dogfight;
    if(countdown_) { --countdown_;if(!dogfight)approach_grid();return false; }
    ++time_;
    if(water_impact_ && ticks_-water_impact_->tick>=rate)water_impact_.reset();
    if(ground_impact_ && ticks_-ground_impact_->tick>=rate)ground_impact_.reset();
    if(down_ticks_) {
        if(--down_ticks_==0) { respawn();protected_ticks_=reset_protection; }
        else if(water_impact_) {
            craft_.position=craft_.position+forward(craft_.yaw,craft_.pitch)*(craft_.speed*dt);
            craft_.speed*=.965f;
            craft_.position.y-=22.f*dt;
            craft_.bank+=.9f*dt;
        }else if(ground_impact_)craft_.bank+=2.6f*dt;
        return false;
    }
    if(protected_ticks_)--protected_ticks_;
    if(health_delay_)--health_delay_;
    else if(dogfight)health_=std::min(float(max_health),health_+11.f*dt);
    const auto recover=[this] { ++recoveries_;respawn(); };
    if(input.recover && !dogfight) { recover();return false; }
    const auto drift=fly_maneuver(input);
    const bool slowed=slow_ticks_!=0;
    if(slowed)--slow_ticks_;
    if(input.brake)surge_ticks_=0;
    const bool surging=surge_ticks_!=0;
    if(surging)--surge_ticks_;
    const bool manual_boost=input.boost && !input.brake && !slowed && craft_.boost_charge>.015f;
    craft_.boosting=surging || manual_boost;
    craft_.boost_charge=std::clamp(craft_.boost_charge+(surging?0.f:manual_boost?-.48f:input.boost && !slowed?0.f:.23f)*dt,0.f,1.f);
    const auto pace=dogfight?1.f-.12f*std::min(input.pace_reduction,2u):1.f;
    const auto target_speed=(input.brake?52.f:surging?440.f:manual_boost?258.f:input.accelerate?122.f:cruise)*power_*pace;
    const auto response=input.brake?5.2f:surging?4.7f:manual_boost?3.8f:3.f;
    craft_.speed+=(target_speed*(slowed?.68f:1.f)-craft_.speed)*(response*dt);
    const auto to=craft_.position+forward(craft_.yaw,craft_.pitch)*(craft_.speed*dt)+drift;
    if(const auto water=course_.water_level(to); water && to.y<=*water+1.6f) {
        craft_.position=to;
        ++recoveries_;
        go_down(water);
        return false;
    }
    if(dogfight && std::hypot(to.x-Course::arena.x,to.z-Course::arena.z)>Course::arena_radius+160.f) {
        go_down();return false;
    }
    const auto blocked=[&](Vec p){return course_.blocked(p,course_.water_level(p)?1.6f:Course::hull_radius);};
    const auto mid=(craft_.position+to)*.5f;
    const auto midpoint_blocked=blocked(mid);
    if(midpoint_blocked || blocked(to)) {
        const auto hit=midpoint_blocked?mid:to;
        if(course_.solid(hit,course_.water_level(hit)?1.6f:Course::hull_radius)) {
            auto clear=craft_.position,solid=hit;
            for(unsigned i=0;i<6;++i) {
                const auto probe=(clear+solid)*.5f;
                if(blocked(probe))solid=probe;else clear=probe;
            }
            ++recoveries_;
            craft_.position=clear;
            craft_.speed=0;
            ground_impact_=GroundImpact{solid,ticks_};
            go_down();
        }else if(dogfight)go_down();else recover();
        return false;
    }
    if(!dogfight) {
        const auto& gate=course_.gates[next_gate_];
        if(crosses_gate(gate,craft_.position,to)) {
            missed_gate_=false;
            ++next_gate_;
            if(finished()) {
                laps_.finish(time_ticks());
                if(time_trial() || laps_.completed()<race_laps_) {
                    next_gate_=0;
                    reset_pickups();
                }
            }
        }else if(passed_checkpoint_plane(craft_.position,to,gate.center,gate.direction))missed_gate_=true;
    }
    if(dogfight && !input.brake)for(const auto& gate:Course::dogfight_rings) {
        if(!crosses_gate(gate,craft_.position,to) && !crosses_gate(gate,to,craft_.position))continue;
        surge_ticks_=surge_duration;
        craft_.speed=std::max(craft_.speed,310.f*power_);
        craft_.boost_charge=1.f;
        craft_.boosting=true;
        break;
    }
    if(refill_ticks_)--refill_ticks_;
    craft_.position=to;
    if(!dogfight && craft_.boost_charge<.995f)attract_pickups();
    skim_water();
    if(fire_cooldown_)--fire_cooldown_;
    if(input.fire && !fire_cooldown_) {
        fire_volley();
        if(dogfight)fire_cooldown_+=8*std::min(input.pace_reduction,2u);
    }
    return true;
}

std::uint32_t Run::digest(std::uint32_t seed) const {
    for(auto metric:{craft_.position.x,craft_.position.y,craft_.position.z,craft_.yaw,craft_.pitch,craft_.bank,
                     craft_.speed,craft_.boost_charge,power_})seed=(seed^std::bit_cast<std::uint32_t>(metric))*16777619u;
    for(auto state:{next_gate_,countdown_,recoveries_,unsigned(time_),slow_ticks_,fire_cooldown_,
        down_ticks_,protected_ticks_,health_delay_,shield_,surge_ticks_,std::bit_cast<unsigned>(health_),
        unsigned(missed_gate_),unsigned(stunt_.kind),stunt_.age,laps_.completed()})seed=(seed^state)*16777619u;
    for(auto value:{stunt_.pitch,stunt_.bank,stunt_.side})seed=(seed^std::bit_cast<unsigned>(value))*16777619u;
    seed=(seed^unsigned(previous_side_action_))*16777619u;
    for(const auto& gesture:gestures_)
        for(auto state:{unsigned(gesture.previous),unsigned(gesture.first),gesture.tick})seed=(seed^state)*16777619u;
    for(const auto& pickup:pickups_) {
        seed=(seed^unsigned(pickup.collected)^unsigned(pickup.pulling)<<1)*16777619u;
        if(pickup.pulling && !pickup.collected)for(auto metric:{pickup.position.x,pickup.position.y,pickup.position.z})
            seed=(seed^std::bit_cast<unsigned>(metric))*16777619u;
    }
    for(const auto& pulse:pulses_) {
        seed=(seed^pulse.ticks_left)*16777619u;
        if(pulse.ticks_left)for(auto component:{pulse.head.x,pulse.head.y,pulse.head.z,pulse.direction.x,pulse.direction.y,pulse.direction.z})
            seed=(seed^std::bit_cast<std::uint32_t>(component))*16777619u;
    }
    return seed;
}

Grid::Grid(const Course& course,unsigned drivers,EventSpeed speed,unsigned kill_goal,unsigned race_laps,DogfightDifficulty difficulty,bool coop,unsigned wave_limit):
    course_(course),kill_goal_(kill_goal),race_laps_(race_laps),difficulty_(difficulty),speed_(speed),coop_(coop),wave_limit_(wave_limit) {
    if(drivers<2 || drivers>capacity)throw std::invalid_argument("Flight grids support two to four pilots.");
    if(kill_goal>max_kill_goal)throw std::invalid_argument("Invalid Dogfight kill limit.");
    if(coop_ && (drivers!=capacity || kill_goal))throw std::invalid_argument("Dogfight Co-op needs four squad seats.");
    if(coop_ && wave_limit_>max_coop_waves)throw std::invalid_argument("Invalid Dogfight Co-op wave limit.");
    pilots_.reserve(drivers);
    for(unsigned seat=0;seat<drivers;++seat) {
        auto& pilot=pilots_.emplace_back(course,seat,drivers,speed,combat()?RunMode::dogfight:RunMode::race,race_laps);
        if(coop_)pilot.start_={-930.f+float(seat)*62.f,215.f,-1380.f-float(seat%2)*38.f};
    }
    if(coop_)restart();
}

void Grid::restart() {
    for(auto& pilot:pilots_)pilot.restart();
    winner_.reset();
    finishing_positions_.fill(0);
    kills_.fill(0);
    shield_cooldown_.fill(0);
    finishers_=0;
    ticks_=finish_tick_=0;
    if(coop_) {waves_cleared_=reinforcement_ticks_=0;start_wave();}
}

void Grid::step(std::span<const Input> inputs) {
    if(finished())return;
    ++ticks_;
    if(coop_) {step_coop(inputs);return;}
    std::array<Run::Target,capacity> targets{};
    std::array<bool,capacity> moved{};
    std::array<std::array<unsigned,capacity>,capacity> hits{};
    for(unsigned i=0;i<pilots_.size();++i) {
        if(pilots_[i].finished())continue;
        auto& pilot=pilots_[i];
        const auto previous=pilot.craft().position;
        moved[i]=pilot.move(inputs[i]);
        const auto current=pilot.craft().position;
        targets[i]={moved[i]?previous:current,current,moved[i] && !pilot.finished() && !pilot.protected_from_hits()};
        if(pilots_[i].finished()) {
            finishing_positions_[i]=++finishers_;
            if(!winner_){winner_=i;finish_tick_=ticks_;}
        }
    }
    const auto active=std::span(targets).first(pilots_.size());
    for(unsigned i=0;i<pilots_.size();++i)if(moved[i])pilots_[i].trace_pulses(active,i,hits[i]);
    for(unsigned victim=0;victim<pilots_.size();++victim)for(unsigned shooter=0;shooter<pilots_.size();++shooter) {
        const auto count=hits[shooter][victim];
        if(!count)continue;
        if(!kill_goal_)pilots_[victim].slow_down();
        else if(pilots_[victim].damage(count*Run::pulse_damage)) {
            pilots_[victim].go_down();
            if(++kills_[shooter]>=kill_goal_) { winner_=shooter;return; }
            break;
        }
    }
    if(kill_goal_)collect_shields(moved);
}

void Grid::collect_shields(std::span<const bool> moved) {
    for(unsigned i=0;i<Course::shields.size();++i) {
        if(shield_cooldown_[i]){--shield_cooldown_[i];continue;}
        for(unsigned seat=0;seat<pilots_.size();++seat) {
            auto& pilot=pilots_[seat];
            if(!moved[seat] || pilot.down_ticks_ || pilot.shield_==Run::max_shield ||
                length(pilot.craft().position-Course::shields[i])>36.f)continue;
            pilot.shield_=Run::max_shield;
            shield_cooldown_[i]=14*Run::rate;
            break;
        }
    }
}

unsigned Grid::enemies_left() const {
    return reinforcements_pending_+unsigned(std::ranges::count_if(enemies_,[](const Run& enemy){return enemy.health()>0;}));
}

unsigned Grid::squad_alive() const {
    return unsigned(std::ranges::count_if(pilots_,[](const Run& pilot){return pilot.health()>0;}));
}

void Grid::start_wave() {
    reinforcements_pending_=wave()+1;
    spawn_reinforcements();
}

void Grid::spawn_reinforcements() {
    enemies_.clear();
    Vec center{};
    for(const auto& pilot:pilots_)if(pilot.health()>0)center=center+pilot.craft().position;
    center=center*(1.f/squad_alive());
    const auto count=std::min(reinforcements_pending_,max_coop_enemies);
    const auto formation=[&](Vec anchor,unsigned i) {
        const auto heading=yaw_to(center-anchor);
        const Vec side{std::cos(heading),0,-std::sin(heading)};
        return anchor+side*(64.f*(float(i)-.5f*float(count-1)))+forward(heading,0)*(i%2?70.f:0.f);
    };
    Vec anchor{};
    float best_score=std::numeric_limits<float>::max();
    // Choose the closest safe formation to the squad, checking each spawn against each pilot.
    for(float radius:{1150.f,1600.f,2100.f})for(unsigned slot=0;slot<16;++slot) {
        const float angle=2*pi*(float(slot)+.25f*float((wave()+reinforcements_pending_)%4))/16.f;
        const auto candidate=forward(angle,0)*radius;
        float clearance=std::numeric_limits<float>::max();
        for(unsigned i=0;i<count;++i) {
            const auto spawn=formation(candidate,i);
            for(const auto& pilot:pilots_)if(pilot.health()>0) {
                const auto offset=spawn-pilot.craft().position;
                clearance=std::min(clearance,std::hypot(offset.x,offset.z));
            }
        }
        const float score=clearance<coop_spawn_clearance?5000.f-clearance:std::abs(clearance-1120.f);
        if(score<best_score) {anchor=candidate;best_score=score;}
    }
    reinforcements_pending_-=count;
    enemies_.reserve(count);
    for(unsigned i=0;i<count;++i) {
        auto& enemy=enemies_.emplace_back(course_,0,capacity,speed_,RunMode::dogfight);
        auto launch=formation(anchor,i);
        launch.y=std::max(std::clamp(center.y,170.f,490.f)+35.f+26.f*float(i%2),course_.altitude(launch.x,launch.z)+130.f);
        enemy.start_=launch;
        enemy.respawn();
        const auto approach=center-launch;
        enemy.craft_.yaw=yaw_to(approach);
        enemy.craft_.pitch=std::clamp(pitch_to(approach),-.22f,.22f);
        enemy.countdown_=ticks_?0:Run::countdown_ticks;
        enemy.health_=72.f+18.f*float(difficulty_);
    }
}

void Grid::step_coop(std::span<const Input> inputs) {
    std::array<Run::Target,capacity> squad_targets{};
    std::array<Run::Target,max_coop_enemies> enemy_targets{};
    std::array<bool,capacity> squad_moved{};
    std::array<bool,max_coop_enemies> enemy_moved{};
    const auto advance=[](Run& pilot,Input input,Run::Target& target) {
        if(pilot.health()<=0) {
            if(pilot.down_ticks_)--pilot.down_ticks_;
            return false;
        }
        const auto from=pilot.craft().position;
        const bool moved=pilot.move(input);
        target={from,pilot.craft().position,moved && !pilot.protected_from_hits()};
        return moved;
    };
    for(unsigned i=0;i<capacity;++i)squad_moved[i]=advance(pilots_[i],inputs[i],squad_targets[i]);
    for(unsigned i=0;i<enemies_.size();++i) {
        auto& enemy=enemies_[i];
        enemy.health_delay_=Run::rate; // Enemy hulls take lasting damage within the wave.
        enemy_moved[i]=advance(enemy,combat_input(enemy,pilots_,i+capacity,difficulty_,false),enemy_targets[i]);
        if(enemy.down_ticks_ && enemy.health()>0)enemy.health_=0;
    }
    std::array<unsigned,capacity> squad_hits{};
    std::array<unsigned,max_coop_enemies> enemy_hits{};
    for(unsigned i=0;i<capacity;++i)if(squad_moved[i])
        pilots_[i].trace_pulses(std::span(enemy_targets).first(enemies_.size()),enemy_targets.size(),enemy_hits);
    for(unsigned i=0;i<enemies_.size();++i)if(enemy_moved[i])
        enemies_[i].trace_pulses(squad_targets,squad_targets.size(),squad_hits);
    const auto enemy_damage=5+2*unsigned(difficulty_);
    for(unsigned i=0;i<capacity;++i)if(squad_hits[i] && pilots_[i].damage(squad_hits[i]*enemy_damage))pilots_[i].go_down();
    for(unsigned i=0;i<enemies_.size();++i)if(enemy_hits[i] && enemies_[i].damage(enemy_hits[i]*Run::pulse_damage))enemies_[i].go_down();
    collect_shields(squad_moved);

    if(reinforcement_ticks_) {
        if(--reinforcement_ticks_==0) {
            for(auto& pilot:pilots_)if(pilot.health()<=0) {
                pilot.down_ticks_=0;
                pilot.respawn();
                pilot.protected_ticks_=Run::reset_protection;
            }
            start_wave();
        }
    }else if(squad_alive()) {
        if(!enemies_left()) {
            ++waves_cleared_;
            if(waves_cleared_==wave_limit_)winner_=0;
            else reinforcement_ticks_=4*Run::rate;
        }else if(reinforcements_pending_==enemies_left())spawn_reinforcements();
    }
}

bool Grid::finished() const {
    if(coop_)return (wave_limit_ && waves_cleared_==wave_limit_) || !squad_alive();
    if(kill_goal_)return winner_.has_value();
    return ticks_>=Run::rate*(140*race_laps_+40) || (winner_ && (ticks_-finish_tick_>=Run::rate*20*race_laps_ ||
        std::ranges::all_of(pilots_,&Run::finished)));
}

unsigned Grid::position(unsigned seat) const {
    if(kill_goal_)return 1+unsigned(std::ranges::count_if(std::span(kills_).first(pilots_.size()),
        [&](unsigned score){return score>kills_[seat];}));
    if(finishing_positions_[seat])return finishing_positions_[seat];
    const auto& me=pilots_[seat];
    const auto ahead=[&](const Run& pilot) {
        if(pilot.lap()!=me.lap())return pilot.lap()>me.lap();
        if(pilot.next_gate()!=me.next_gate())return pilot.next_gate()>me.next_gate();
        const auto gate=course_.gates[me.next_gate()];
        return length(gate.center-pilot.craft().position)<length(gate.center-me.craft().position);
    };
    return 1+unsigned(std::ranges::count_if(pilots_,ahead));
}

std::uint32_t Grid::digest() const {
    auto digest=2166136261u;
    for(const auto& pilot:pilots_)digest=pilot.digest(digest);
    if(combat()) {
        digest=(digest^kill_goal_)*16777619u;
        for(auto score:kills_)digest=(digest^score)*16777619u;
        for(auto clock:shield_cooldown_)digest=(digest^clock)*16777619u;
    }
    if(coop_) {
        for(auto state:{ticks_,waves_cleared_,wave_limit_,reinforcement_ticks_,reinforcements_pending_})digest=(digest^state)*16777619u;
        for(const auto& enemy:enemies_)digest=enemy.digest(digest);
    }
    return digest;
}

Input Grid::controls_for(unsigned seat) const {
    const auto& pilot=pilots_[seat];
    if(!combat())return bot_input(course_,pilot,seat);
    if(coop_)return combat_input(pilot,enemies_,seat,DogfightDifficulty::hard,true);
    return combat_input(pilot,pilots_,seat,difficulty_,true);
}

Input Grid::combat_input(const Run& pilot,std::span<const Run> opponents,unsigned seat,DogfightDifficulty difficulty,bool can_resupply) const {
    const auto& craft=pilot.craft();
    const auto edge=craft.position-Course::arena;
    const auto heading=forward(craft.yaw,craft.pitch);
    auto destination=Course::arena;
    const Run* target=nullptr;
    float nearest=6000.f;
    if(std::hypot(edge.x,edge.z)<Course::arena_radius && craft.position.y>55.f) {
        for(const auto& rival:opponents) {
            if(&rival==&pilot || rival.health()<=0 || rival.down_ticks() || rival.protected_from_hits())continue;
            const auto away=rival.craft().position-craft.position;
            const auto distance=length(away);
            const auto cost=distance+170.f*(1-dot(unit(away),heading));
            if(cost>=nearest)continue;
            nearest=cost;
            target=&rival;
            const auto& craft_target=rival.craft();
            destination=craft_target.position+forward(craft_target.yaw,craft_target.pitch)*
                (craft_target.speed*std::min(distance,500.f)/768.f);
        }
        float supply_distance=490.f;
        if(can_resupply && !pilot.shield() && pilot.health()<Run::max_health*.55f)for(unsigned i=0;i<Course::shields.size();++i) {
            const auto distance=length(Course::shields[i]-craft.position);
            if(!shield_active(i) || distance>supply_distance)continue;
            supply_distance=distance;
            destination=Course::shields[i];
            target=nullptr;
        }
    }
    // Take turns opening distance when two aircraft are caught in a tight turning fight.
    if(target && length(target->craft().position-craft.position)<260.f &&
        (ticks_/(Run::rate*3))%pilots_.size()==seat%pilots_.size()) {
        const auto exit=craft.position+forward(craft.yaw,0)*280.f;
        const auto away=exit-Course::arena;
        if(std::hypot(away.x,away.z)<Course::arena_radius) {
            destination=exit;
            target=nullptr;
        }
    }
    // Keep a clear flight path across the volcano, even when tracking a rival below its far side.
    const auto course_heading=unit(Vec{destination.x-craft.position.x,0,destination.z-craft.position.z});
    const auto horizontal=forward(craft.yaw,0);
    const auto floor=[&](Vec p){return std::max(course_.altitude(p.x,p.z),course_.water_level(p).value_or(0.f))+45.f;};
    float climb=0;
    for(float look:{55.f,135.f,245.f}) {
        const auto grade=std::max(floor(craft.position+horizontal*look*.9f),floor(craft.position+course_heading*look));
        climb=std::max(climb,(grade-craft.position.y)/look);
    }
    const auto aim=destination-craft.position;
    const auto yaw=std::remainder(yaw_to(aim)-craft.yaw,2*pi);
    const auto target_pitch=pitch_to(aim);
    const auto desired_pitch=climb>0?std::max(target_pitch,std::atan(climb)+.10f):target_pitch;
    const auto pitch=desired_pitch-craft.pitch;
    const bool brake=std::abs(yaw)>.42f || (target && length(aim)<120.f);
    const auto grade=unsigned(difficulty);
    constexpr std::array ranges{380.f,425.f,470.f};
    const bool fire=target && length(aim)<ranges[grade] && std::abs(yaw)<.077f &&
        std::abs(target_pitch-craft.pitch)<.075f;
    const auto error=grade<2 && target && length(aim)<520.f?
        std::sin(float(ticks_+seat*63)*.021f)*(.031f-.016f*grade):0.f;
    return {std::clamp((yaw+error)*3.1f,-1.f,1.f),std::clamp((desired_pitch+pitch*1.35f)/.66f,-1.f,1.f),
        !brake,brake,false,false,fire,false,2u-grade};
}

Input reference_input(const Course& course,const Run& run,bool digital,bool use_boost) {
    if(run.finished())return {};
    const auto& craft=run.craft();
    const auto& gate=course.gates[run.next_gate()];
    const auto toward=gate.center+gate.direction*16.f-craft.position;
    const auto yaw_error=std::remainder(yaw_to(toward)-craft.yaw,2*pi);
    const auto turn=std::clamp(yaw_error*2.7f,-1.f,1.f);
    const auto climb=std::clamp((pitch_to(toward)+(pitch_to(toward)-craft.pitch)*1.25f)/.66f,-1.f,1.f);
    const auto index=run.next_gate();
    const bool straight=index==2 || index==5 || index==8 || index==12 || index==15 ||
        index==Course::summit_gate || index==Course::summit_gate+2;
    // At higher thrust, brake into the bend by the lake.
    const bool brake=(index==Course::lake_gate && std::abs(yaw_error)>.07f) ||
        (length(toward)<240.f && std::abs(yaw_error)>.42f);
    const bool boost=use_boost && straight && length(toward)>230 && std::abs(yaw_error)<.13f;
    if(!digital)return {turn,climb,false,brake,boost};
    const auto phase=float((run.time_ticks()*37)%101)/101;
    const auto key=[phase](float v) { return phase<std::abs(v)?std::copysign(1.f,v):0.f; };
    return {key(turn),key(climb),false,brake,boost};
}

Input bot_input(const Course& course,const Run& run,unsigned seat) {
    auto input=reference_input(course,run,false,(run.next_gate()+seat)%3!=0);
    input.accelerate=seat%2==0 && std::abs(input.turn)<.2f &&
        (run.next_gate()<Course::tunnel_in || run.next_gate()>Course::tunnel_out);
    return input;
}

}
