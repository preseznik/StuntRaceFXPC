#include "srf/flight.hpp"
#include <algorithm>
#include <bit>
#include <cmath>
#include <numbers>
#include <stdexcept>

namespace srf::flight {
namespace {
constexpr float pi=std::numbers::pi_v<float>;
constexpr float dt=1.f/Run::rate;
constexpr float cruise=106.f;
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

Course::Course() {
    const std::array<Vec,gate_count> positions{{
        {-1170,69,-821},{-812,61,-1018},{-685,76,-1660},{-410,103,-2090},
        {-220,126,-2260},{230,109,-2265},{540,128,-1930},{665,152,-1400},
        {595,168,-651},entrance,tunnel_center(.5f),outlet,
        {423,276,906},{546,228,1210},{947,210,1110},{1150,151,752},
        {928,115,645},{694,373,248},{337,470,284},{-145,587,299}
    }};
    for(unsigned i=0;i<positions.size();++i) {
        const auto inbound=unit(positions[i]-(i?positions[i-1]:start));
        const auto in_bore=i>=tunnel_in && i<=tunnel_out;
        const auto direction=in_bore?unit(bore_axis):
            i+1<positions.size()?unit(inbound+unit(positions[i+1]-positions[i])):inbound;
        const float radius=in_bore?63.f:i==village_gate || i==lake_gate?68.f:i==summit_gate?114.f:96.f;
        gates[i]={positions[i],direction,radius};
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

Run::Run(const Course& course,unsigned seat,unsigned drivers,EventSpeed speed):course_(course),power_(event_power(speed)) {
    const auto right=unit(cross(Vec{0,1,0},course.gates.front().center-course.start));
    start_=course.start+right*(26.f*(float(seat)-.5f*float(drivers-1)));
    restart();
}

void Run::respawn() {
    const auto pos=next_gate_?course_.gates[next_gate_-1].center+course_.gates[next_gate_-1].direction*12.f:start_;
    const auto direction=course_.gates[next_gate_].center-pos;
    craft_={pos,yaw_to(direction),pitch_to(direction),0,cruise*power_,1,false};
    pulses_={};
    impacts_={};
    refill_ticks_=fire_cooldown_=slow_ticks_=0;
}

void Run::restart() {
    next_gate_=recoveries_=0;
    time_=0;
    countdown_=countdown_ticks;
    paused_=false;
    collected_.fill(false);
    respawn();
}

void Run::fire_volley() {
    const auto direction=forward(craft_.yaw,craft_.pitch);
    const auto side=unit(cross(Vec{0,1,0},direction));
    const auto right=side*std::cos(craft_.bank)+cross(direction,side)*std::sin(craft_.bank);
    for(float wing:{-1.f,1.f}) {
        const auto slot=std::ranges::find(pulses_,0u,&Pulse::ticks_left);
        if(slot==pulses_.end())break;
        *slot={craft_.position+direction*9.f+right*(4.4f*wing),direction,right,pulse_lifetime};
    }
    fire_cooldown_=fire_interval;
}

void Run::trace_pulses(std::span<const Target> targets,unsigned seat,std::span<bool> hits) {
    for(auto& impact:impacts_)if(impact.ticks_left)--impact.ticks_left;
    for(auto& pulse:pulses_) {
        if(!pulse.ticks_left)continue;
        const auto movement=pulse.direction*6.4f;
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
            const auto t=sphere_hit(pulse.head-targets[i].from,movement-(targets[i].to-targets[i].from),14.f);
            if(t<contact){contact=t;victim=i;}
        }
        if(contact<=1) {
            const auto point=pulse.head+movement*contact;
            auto normal=pulse.direction*-1;
            if(victim<targets.size()) {
                hits[victim]=true;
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

bool Run::move(Input input) {
    if(paused_ || finished())return false;
    if(countdown_) { --countdown_;return false; }
    ++time_;
    const auto recover=[this] { ++recoveries_;respawn(); };
    if(input.recover) { recover();return false; }
    const auto turn=std::clamp(input.turn,-1.f,1.f),climb=std::clamp(input.climb,-1.f,1.f);
    craft_.yaw=std::remainder(craft_.yaw+turn*(input.brake?1.52f:1.03f)*dt,2*pi);
    craft_.pitch+=(climb*.66f-craft_.pitch)*(4.f*dt);
    craft_.bank+=(-turn*.77f-craft_.bank)*(5.f*dt);
    const bool slowed=slow_ticks_!=0;
    if(slowed)--slow_ticks_;
    craft_.boosting=input.boost && !input.brake && !slowed && craft_.boost_charge>.015f;
    craft_.boost_charge=std::clamp(craft_.boost_charge+(craft_.boosting?-.48f:input.boost && !slowed?0.f:.23f)*dt,0.f,1.f);
    const auto target_speed=(input.brake?52.f:craft_.boosting?258.f:input.accelerate?122.f:cruise)*power_;
    const auto response=input.brake?5.2f:craft_.boosting?3.8f:3.f;
    craft_.speed+=(target_speed*(slowed?.68f:1.f)-craft_.speed)*(response*dt);
    const auto to=craft_.position+forward(craft_.yaw,craft_.pitch)*(craft_.speed*dt);
    if(course_.blocked(to) || course_.blocked((craft_.position+to)*.5f)) { recover();return false; }
    if(crosses_gate(course_.gates[next_gate_],craft_.position,to))++next_gate_;
    if(refill_ticks_)--refill_ticks_;
    if(craft_.boost_charge<.995f) {
        const auto movement=to-craft_.position;
        const auto distance_sq=dot(movement,movement);
        for(std::size_t i=0;i<collected_.size();++i) {
            if(collected_[i])continue;
            const auto center=Course::boost_pickups[i];
            const auto t=std::clamp(dot(center-craft_.position,movement)/distance_sq,0.f,1.f);
            const auto gap=craft_.position+movement*t-center;
            if(dot(gap,gap)>Course::pickup_radius*Course::pickup_radius)continue;
            collected_[i]=true;
            craft_.boost_charge=1.f;
            refill_ticks_=Run::rate;
            break;
        }
    }
    craft_.position=to;
    if(fire_cooldown_)--fire_cooldown_;
    if(input.fire && !fire_cooldown_)fire_volley();
    return true;
}

std::uint32_t Run::digest(std::uint32_t seed) const {
    for(auto metric:{craft_.position.x,craft_.position.y,craft_.position.z,craft_.yaw,craft_.pitch,craft_.bank,
                     craft_.speed,craft_.boost_charge,power_})seed=(seed^std::bit_cast<std::uint32_t>(metric))*16777619u;
    for(auto state:{next_gate_,countdown_,recoveries_,unsigned(time_),slow_ticks_,fire_cooldown_})seed=(seed^state)*16777619u;
    for(bool collected:collected_)seed=(seed^unsigned(collected))*16777619u;
    for(const auto& pulse:pulses_) {
        seed=(seed^pulse.ticks_left)*16777619u;
        if(pulse.ticks_left)for(auto component:{pulse.head.x,pulse.head.y,pulse.head.z,pulse.direction.x,pulse.direction.y,pulse.direction.z})
            seed=(seed^std::bit_cast<std::uint32_t>(component))*16777619u;
    }
    return seed;
}

Grid::Grid(const Course& course,unsigned drivers,EventSpeed speed):course_(course) {
    if(drivers<2 || drivers>capacity)throw std::invalid_argument("Flight grids support two to four pilots.");
    pilots_.reserve(drivers);
    for(unsigned seat=0;seat<drivers;++seat)pilots_.emplace_back(course,seat,drivers,speed);
}

void Grid::restart() {
    for(auto& pilot:pilots_)pilot.restart();
    winner_.reset();
    finishing_positions_.fill(0);
    finishers_=0;
    ticks_=finish_tick_=0;
}

void Grid::step(std::span<const Input> inputs) {
    if(finished())return;
    ++ticks_;
    std::array<Run::Target,capacity> targets{};
    std::array<bool,capacity> moved{},hits{};
    for(unsigned i=0;i<pilots_.size();++i) {
        if(pilots_[i].finished())continue;
        auto& pilot=pilots_[i];
        const auto previous=pilot.craft().position;
        moved[i]=pilot.move(inputs[i]);
        const auto current=pilot.craft().position;
        targets[i]={moved[i]?previous:current,current,moved[i] && !pilot.finished()};
        if(pilots_[i].finished()) {
            finishing_positions_[i]=++finishers_;
            if(!winner_){winner_=i;finish_tick_=ticks_;}
        }
    }
    const auto active=std::span(targets).first(pilots_.size());
    for(unsigned i=0;i<pilots_.size();++i)if(moved[i])pilots_[i].trace_pulses(active,i,hits);
    for(unsigned i=0;i<pilots_.size();++i)if(hits[i])pilots_[i].slow_down();
}

bool Grid::finished() const {
    return ticks_>=Run::rate*180 || (winner_ && (ticks_-finish_tick_>=Run::rate*20 ||
        std::ranges::all_of(pilots_,&Run::finished)));
}

unsigned Grid::position(unsigned seat) const {
    if(finishing_positions_[seat])return finishing_positions_[seat];
    const auto& me=pilots_[seat];
    const auto ahead=[&](const Run& pilot) {
        if(pilot.next_gate()!=me.next_gate())return pilot.next_gate()>me.next_gate();
        const auto gate=course_.gates[me.next_gate()];
        return length(gate.center-pilot.craft().position)<length(gate.center-me.craft().position);
    };
    return 1+unsigned(std::ranges::count_if(pilots_,ahead));
}

std::uint32_t Grid::digest() const {
    auto digest=2166136261u;
    for(const auto& pilot:pilots_)digest=pilot.digest(digest);
    return digest;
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
    const bool straight=index==2 || index==5 || index==8 || index==12 || index==15 || index==Course::summit_gate;
    // At higher thrust, brake into the bend by the lake.
    const bool brake=run.power()>1.f && index==Course::lake_gate && std::abs(yaw_error)>.10f;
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
