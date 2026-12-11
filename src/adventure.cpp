#include "srf/adventure.hpp"
#include "srf/driving_input.hpp"
#include <algorithm>
#include <cmath>
#include <fstream>
#include <limits>
#include <windows.h>

namespace srf::adventure {
namespace {
constexpr int first_prize=300,repeat_prize=100;
constexpr unsigned max_ticks=hz*60*60*24;
void create_parent(const std::filesystem::path& file) {
    if(file.has_parent_path())std::filesystem::create_directories(file.parent_path());
}
Vehicle make_car(const Rom& rom,unsigned car,RacePosition p,std::uint16_t yaw) {
    const auto definition=rom.u16(Rom::lorom_offset(0x03b6f1)+2*car);
    auto v=create_vehicle(rom.bytes(),definition,p,yaw,1,rom.bytes()[Rom::lorom_offset(0x03b7b1)+car]&3,0);
    v.body.word(0x1c)|=8;
    return v;
}
}
namespace {
constexpr std::array<unsigned,8> thresholds{0,250,650,1150,1800,2450,3150,3900};
constexpr unsigned xp_cap=1000000000;
}
unsigned Profile::level() const {
    return unsigned(std::upper_bound(thresholds.begin(),thresholds.end(),xp)-thresholds.begin());
}
unsigned Profile::next_level_xp() const {
    return level()<thresholds.size()?thresholds[level()]:0;
}
void Profile::finish_circuit(unsigned id,unsigned ticks,unsigned place){
    if(id>=circuit_count || !ticks || ticks>max_ticks || place<1 || place>4 || level()<1+id/3)return;
    auto& best_time=circuit_best[id];
    const unsigned earned=(best_time?80:200)+25*(4-place);
    xp=std::min(xp_cap,xp+earned);
    credits=std::min(1000000000,credits+int(earned));
    if(!best_time || ticks<best_time)best_time=ticks;
}
bool Profile::unlocked(Event e) const {
    if(best[e])return true;
    switch(e){
    case ferry_dash:return true;
    case star_run:return best[ferry_dash] || level()>=2;
    case downhill:return best[star_run] || level()>=3;
    case island_run:return best[ferry_dash] && best[star_run] && best[downhill];
    default:return false;
    }
}
std::string Profile::requirement(Event e) const {
    if(unlocked(e))return {};
    if(e==star_run)return "Finish the ferry or reach Lv 2";
    if(e==downhill)return "Finish Quarry Stars or reach Lv 3";
    for(auto lead:{ferry_dash,star_run,downhill})if(!best[lead])return std::string("Finish ")+event_names[lead];
    return {};
}
int Profile::reward(Event e,unsigned ticks) {
    if(!ticks || ticks>max_ticks || !unlocked(e))return 0;
    const int amount=(best[e]?repeat_prize:first_prize)*(e==island_run?2:1);
    xp=std::min(xp_cap,xp+(best[e]?80u:200u));
    if(!best[e] || ticks<best[e])best[e]=ticks;
    credits=std::min(credits,1000000000-amount)+amount;
    return amount;
}
std::optional<unsigned> home_at(Point p){
    for(unsigned i=0;i<homes.size();++i){
        const auto delta=p-homes[i].bay();
        if(std::abs(delta.x)<365 && std::abs(delta.z)<455)return i;
    }
    return {};
}
bool Profile::set_home(unsigned i){
    if(i>=homes.size())return false;
    if(!has_home(i)){
        if(credits<homes[i].price)return false;
        credits-=homes[i].price;
        garages|=1u<<i;
    }
    home=i;
    return true;
}
const Vendor* vendor_at(Point p) {
    for(const auto& shop:vendors)if(distance(p,shop.bay)<1600 || distance(p,shop.building())<1300)return &shop;
    return nullptr;
}
bool Profile::owns(unsigned item) const {
    if(item>=item_count)return false;
    if(item<boost_kit)return owned&(1<<item);
    if(item==boost_kit)return boost;
    if(item==endurance)return tank==flight_seconds.size()-1;
    return fleet&(1u<<item);
}
bool Profile::available(unsigned item) const {
    return item<item_count && level()>=offers[item].level && (item!=endurance || owns(tern));
}
bool Profile::purchase(unsigned item) {
    if(!available(item))return false;
    if(owns(item)){
        if(item>=boost_kit)return false;
        selected=int(item);
        return true;
    }
    if(credits<offers[item].price)return false;
    credits-=offers[item].price;
    if(item<boost_kit){owned|=1<<item;selected=int(item);}
    else if(item==boost_kit)boost=true;
    else if(item==endurance)++tank;
    else fleet|=1u<<item;
    return true;
}
ProfileLock::ProfileLock(const std::filesystem::path& file) {
    create_parent(file);
    auto path=file;path+=L".lock";
    handle_=CreateFileW(path.c_str(),GENERIC_READ|GENERIC_WRITE,0,nullptr,OPEN_ALWAYS,
        FILE_ATTRIBUTE_NORMAL|FILE_FLAG_DELETE_ON_CLOSE,nullptr);
    if(handle_==INVALID_HANDLE_VALUE)throw std::runtime_error("Cannot open the Adventure Trax save for exclusive play.");
}
ProfileLock::~ProfileLock(){CloseHandle(handle_);}
Profile Profile::load(const std::filesystem::path& file) {
    if(!std::filesystem::exists(file))return {};
    std::ifstream in(file);
    Profile p;
    std::string tag;
    if(!(in>>tag) || (tag!="ADVENTURE1" && tag!="ADVENTURE2" && tag!="ADVENTURE3" && tag!="ADVENTURE4" && tag!="ADVENTURE5" && tag!="ADVENTURE6"))throw std::runtime_error("Unknown Adventure Trax save.");
    const bool legacy=tag=="ADVENTURE1";
    const bool main_circuits_only=tag=="ADVENTURE2";
    bool old_bridge=false;
    if(!(in>>p.credits>>p.owned>>p.selected>>p.boost) || (legacy && !(in>>old_bridge)) ||
       !(in>>p.discovered) || (!legacy && !(in>>p.xp)) ||
       p.credits<0 || p.credits>1000000000 || p.owned<1 || p.owned>7 || p.selected<0 || p.selected>2 ||
       !(p.owned&(1<<p.selected)) || p.discovered<1 || p.discovered>=(1<<site_count) || p.xp>xp_cap)
        throw std::runtime_error("Invalid Adventure Trax save.");
    const auto records=[&](auto& times){
        for(auto& record:times)if(!(in>>record) || record>max_ticks)throw std::runtime_error("Invalid Adventure Trax record.");
    };
    records(p.best);
    if(legacy)p.xp=200*unsigned(std::ranges::count_if(p.best,[](unsigned t){return t!=0;}));
    else {
        auto circuit_times=std::span(p.circuit_best).first(main_circuits_only?main_circuit_count:circuit_count);
        records(circuit_times);
    }
    if(tag=="ADVENTURE4" || tag=="ADVENTURE5" || tag=="ADVENTURE6"){
        constexpr unsigned valid=(1u<<skimmer)|(1u<<switchback)|(1u<<tern)|(1u<<solar_tern);
        if(!(in>>p.fleet>>p.tank) || (p.fleet&~valid) || p.tank>=flight_seconds.size() || (p.tank && !p.owns(tern)))
            throw std::runtime_error("Invalid Adventure Trax fleet.");
        for(auto item:{skimmer,switchback,tern,solar_tern})
            if(p.owns(item) && !p.available(item))throw std::runtime_error("Locked Adventure Trax vehicle.");
    }
    if((tag=="ADVENTURE5" || tag=="ADVENTURE6") && (!(in>>p.garages>>p.home) || !(p.garages&1) ||
       p.garages>=(1u<<homes.size()) || !p.has_home(p.home)))
        throw std::runtime_error("Invalid Adventure Trax garage.");
    if(tag=="ADVENTURE6" && (!(in>>p.found) || p.found>=(1u<<pickups.size())))
        throw std::runtime_error("Invalid Adventure Trax collection.");
    if(!(in>>tag) || tag!="END" || (in>>tag))throw std::runtime_error("Incomplete Adventure Trax save.");
    return p;
}
void Profile::save(const std::filesystem::path& file) const {
    create_parent(file);
    auto temp=file;temp+=L".tmp";
    std::ofstream out(temp,std::ios::trunc);
    out<<"ADVENTURE6\n"<<credits<<' '<<owned<<' '<<selected<<' '<<boost<<' '<<discovered<<' '<<xp<<'\n';
    for(auto t:best)out<<t<<' ';
    for(auto t:circuit_best)out<<t<<' ';
    out<<'\n'<<fleet<<' '<<tank<<'\n'<<garages<<' '<<home<<'\n'<<found<<"\nEND\n";out.close();
    if(!out || !MoveFileExW(temp.c_str(),file.c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH))
        throw std::runtime_error("Could not save Adventure Trax progress.");
}
namespace {
int obstacle_cell(double v){return int(std::floor(v/4096.));}
template<class Add> void cover_cells(Point a,Point b,Add add){
    // Include a full step at boost speed, even across a bucket boundary.
    for(int x=obstacle_cell(std::min(a.x,b.x)-1000);x<=obstacle_cell(std::max(a.x,b.x)+1000);++x)
        for(int z=obstacle_cell(std::min(a.z,b.z)-1000);z<=obstacle_cell(std::max(a.z,b.z)+1000);++z)add(x,z);
}
bool near_wall(Point p,const CourseWall& w){
    return p.x>=std::min(w.a.x,w.b.x)-1000 && p.x<=std::max(w.a.x,w.b.x)+1000 &&
           p.z>=std::min(w.a.z,w.b.z)-1000 && p.z<=std::max(w.a.z,w.b.z)+1000;
}
void translate_wall(CourseWall& wall,Point delta,int dy){
    for(auto* v:{&wall.a,&wall.b}){v->x+=int(delta.x);v->z+=int(delta.z);v->y+=dy;}
    wall.top_a+=dy;wall.top_b+=dy;
}
}
void Roadside::wall(Point a,Point b,double bottom_a,double bottom_b,double height){
    if(distance(a,b)<2)return;
    const CourseWall w{{int(std::round(a.x)),int(std::round(bottom_a)),int(std::round(a.z))},
        {int(std::round(b.x)),int(std::round(bottom_b)),int(std::round(b.z))},
        int(std::round(bottom_a-height)),int(std::round(bottom_b-height))};
    cover_cells(a,b,[&](int x,int z){cells[{x,z}].walls.push_back(w);});
}
void Roadside::tree(Trunk t){
    cover_cells(t.p,t.p,[&](int x,int z){cells[{x,z}].trees.push_back(t);});
}
const Roadside::Cell* Roadside::near_car(Point p) const {
    const auto it=cells.find({obstacle_cell(p.x),obstacle_cell(p.z)});
    return it==cells.end()?nullptr:&it->second;
}
void Drive::strike_trees(Point previous,std::span<const Trunk> trees){
    const auto travel=position()-previous;
    const double len=std::hypot(travel.x,travel.z);
    if(len<1.)return;
    auto& body=vehicle_.body;
    const auto y=std::int16_t(body.word(0x20));
    const auto direction=travel*(1./len);
    for(const auto& tree:trees){
        const auto d=tree.p-previous;
        const auto along=std::clamp(d.x*direction.x+d.z*direction.z,0.,len);
        if(y>tree.base+60 || y<tree.base-tree.height-80 ||
           distance(tree.p,previous+direction*along)>tree.radius+90.)continue;
        if(!fallen_.try_emplace(tree_key(tree.p),TreeFall{direction,ticks_}).second)continue;
        for(int word:{0x2e,0x32,0x4a})body.word(word)=std::uint16_t(std::int16_t(body.word(word))*92/100);
    }
}
Drive::Drive(const Rom& rom,const Island& island,Profile& profile)
    :rom_(rom),island_(island),profile_(profile),directions_(extract_opponent_tuning(rom)) {
    const auto& house=homes.at(profile.home);
    spawn(house.exit,!profile.home?garage_heading:house.facing()>0?0:32768);
}
void Drive::spawn(Point p,std::uint16_t yaw,std::optional<int> safe_height) {
    craft_.reset();
    native_=nullptr;bridges_={};candidates_={};
    origin_={std::round(p.x),std::round(p.z)};
    // An intentional spawn on a causeway starts on the deck. Water depth is
    // relevant when falling from it, after the car has entered the simulation.
    const auto height=safe_height?*safe_height:island_.surface(p,island_.land_height(p)-160,bridge_position(),false).y;
    vehicle_=make_car(rom_,unsigned(profile_.selected),{0,std::int16_t(height-72),0},yaw);
    tuning_=extract_vehicle_tuning(rom_.bytes(),vehicle_.body.word(0x6e));
    if(profile_.boost)tuning_.words[1]=std::uint16_t(tuning_.words[1]*5/4);
    wheels_=extract_wheel_contact_tuning(rom_,tuning_.contact_parameters);
    context_={};input_={};safe_=p;safe_yaw_=yaw;safe_height_=height;
}
Vehicle Drive::parked(unsigned car,Point p) const {
    const auto offset=p-origin_;
    return make_car(rom_,car,{std::int16_t(offset.x),std::int16_t(island_.ground(p)-64),std::int16_t(offset.z)},0);
}
Vehicle Drive::rival(unsigned car,const TrackPose& pose) const {
    return make_car(rom_,car,{0,std::int16_t(pose.y-70),0},pose.yaw);
}
bool Drive::stopped() const {
    if(craft_)return std::abs(craft_->speed)<.5;
    return std::abs(std::int16_t(vehicle_.body.word(0x4a)))<5 && vehicle_.body.word(0x44)<4;
}
double Drive::bridge_position() const {
    const double seconds=double(bridge_clock())/hz;
    if(seconds<12)return 1;
    if(seconds<14)return (14-seconds)*.5;
    return std::clamp((seconds-19)*.5,0.,1.);
}
double Drive::heading() const {
    return craft_?-craft_->yaw:vehicle_.body.word(0x24)*6.28318530718/65536.;
}
std::optional<Point> Drive::launch_point() const {
    const auto p=position();
    if(const auto* vendor=vendor_at(p);vendor && vendor->type==Dealer::docks && island_.water(vendor->launch()))
        return vendor->launch();
    if(island_.water(p))return p;
    // Also allow launching from a beach, but never teleport across the island.
    for(double r:{260.,540.,950.,1450.})for(int i=0;i<16;++i){
        const Point dir{std::sin(i*.392699082),std::cos(i*.392699082)};
        const auto q=p+dir*r;
        if(island_.water(q) && island_.water(q+dir*120))return q;
    }
    return {};
}
bool Drive::can_switch(unsigned item) const {
    return profile_.owns(item) && item!=boost_kit && item!=endurance &&
        (offers[item].dealer!=Dealer::docks || launch_point().has_value());
}
bool Drive::switch_to(unsigned item) {
    if(!can_switch(item))return false;
    if(item<boost_kit){
        profile_.selected=int(item);
        if(craft_)return_to_road();
        else spawn(position(),vehicle_.body.word(0x24));
        return true;
    }
    if(craft_ && craft_->item==item)return true;
    Craft next{};
    next.item=item;next.p=position();next.yaw=-heading();
    if(next.flying()){
        next.speed=48;
        next.height=std::min(island_.land_height(next.p),0.)-5200;
        if(craft_ && craft_->flying())next.height=craft_->height;
        if(item==tern)next.remaining=flight_seconds[profile_.tank]*hz;
    }else{
        next.p=*launch_point();
        if(distance(position(),next.p)>1.)next.yaw=std::atan2(next.p.x-position().x,next.p.z-position().z);
        next.height=island_.ocean(next.p)?525.:140.;
    }
    native_=nullptr;
    craft_=next;
    return true;
}
void Drive::return_to_road() {
    // Never put a car on open water, inside a tunnel, or on a moving bridge.
    const auto p=position();
    double best=std::numeric_limits<double>::max();
    TrackPose landing{};
    for(const auto& road:island_.roads){
        if(road.venue>=0 || road.road==bridge || road.road==tunnel || road.road==viaduct || road.road==circuit_road)continue;
        const auto v=road.b-road.a,d=p-road.a;
        const auto t=std::clamp((d.x*v.x+d.z*v.z)/std::max(1.,v.x*v.x+v.z*v.z),0.,1.);
        const auto q=road.a+v*t;
        const double range=distance(q,p);
        if(range>=best || island_.water(q))continue;
        best=range;
        const double dir=v.x*std::sin(craft_->yaw)+v.z*std::cos(craft_->yaw)<0?-1.:1.;
        landing={q,island_.deck(q,road,bridge_position()),std::uint16_t(int(-std::atan2(dir*v.x,dir*v.z)*65536./6.28318530718))};
    }
    if(best==std::numeric_limits<double>::max())spawn(safe_,safe_yaw_,safe_height_);
    else spawn(landing.p,landing.yaw,int(std::round(landing.y)));
}
// Anchor each funnel once so turning around never drags it along with the car.
void Front::advance(unsigned tick,Point player,double heading){
    const float t=float(tick%(240*hz))/hz;
    const auto ease=[&](float a,float b){
        const float f=std::clamp((t-a)/(b-a),0.f,1.f);
        return f*f*(3-2*f);
    };
    haze=ease(28,65)*(1-ease(88,116))+.65f*ease(178,207)*(1-ease(210,235));
    rain=ease(90,119)*(1-ease(171,205));
    gust=rain*(.75f+.25f*std::sin(t*1.19f))*std::sin(t*.58f);
    const auto strength=ease(119,134)*(1-ease(159,177));
    if(strength>0 && !funnel)
        center=player+Point{-std::sin(heading),std::cos(heading)}*27500.-Point{11500.,0};
    if(strength>0)center=center+Point{44.,-12.};
    funnel=strength;
    flash=rain*std::max(0.f,1.f-std::fmod(t,13.7f)*3.f);
}
Point Front::wind(Point p) const {
    const auto v=center-p;
    const double force=funnel*std::clamp(1.-distance(p,center)/17000.,0.,1.);
    return Point{gust,.32*gust}+Point{v.x-v.z,v.z+v.x}*(force/std::max(1200.,distance(p,center)));
}
void Drive::gust(Point wind){
    if(craft_){
        if(craft_->flying())craft_->yaw+=wind.x*.008;
        return;
    }
    auto& b=vehicle_.body;
    if(std::abs(std::int16_t(b.word(0x4a)))<40)return;
    const double strength=b.word(0x44)==4?18.:9.;
    for(int i:{0,1}){
        auto& v=b.word(0x2e + i*4);
        v=std::uint16_t(std::clamp(int(std::int16_t(v))+int(std::round(strength*(i?wind.z:wind.x))),-32768,32767));
    }
}
void Drive::recover() {
    if(craft_)return_to_road();
    else spawn(safe_,safe_yaw_,safe_height_);
    recovered=true;
}
void Drive::move_craft(std::uint16_t input,std::optional<std::int16_t> steering) {
    auto& c=*craft_;
    if(c.item==tern && !--c.remaining){recover();return;}
    const bool air=c.flying(),gas=input&0x10,brake=input&0x40,boost=input&0x400;
    const double steer=steering?*steering/32768.:double(bool(input&2))-double(bool(input&1));
    const double maximum=offers[c.item].speed/3.6;
    const double target=air?(brake?32.:gas||boost?maximum:maximum*.68):
        brake?-6.:gas||boost?maximum:0.;
    const double accel=brake?22.:boost?19.:air?14.:9.;
    c.speed+=std::clamp(target-c.speed,-accel/hz,accel/hz);
    c.bank+=(-steer*(air?.70:.34)-c.bank)*.28;
    c.yaw+=steer*(air?1.05:c.item==switchback?2.1:1.75)/hz*(c.speed<0?-1.:1.);
    const Point nose{std::sin(c.yaw),std::cos(c.yaw)};
    const auto travel=nose*(c.speed*90./hz);
    const auto uv=to_atlas(c.p+travel);
    if(uv.x<0 || uv.x>1536 || uv.z<0 || uv.z>1024)c.speed=0;
    else if(air){
        c.p=c.p+travel;
        const double terrain=std::min(island_.land_height(c.p),0.);
        const double ahead=std::min(island_.land_height(c.p+nose*3500.),0.);
        const double wanted=std::min(terrain,ahead)-(brake?3500:gas?10500:6800);
        const double old=c.height;
        c.height=std::min(terrain-3100.,old+std::clamp((wanted-old)*.09,-200.,180.));
        c.pitch+=std::clamp(std::atan2(old-c.height,90*c.speed/hz)-c.pitch,-.045,.045);
    }else{
        // Sweep the bow as well as the centre to keep the hull out of the banks.
        const int steps=std::max(1,int(std::ceil(distance({},travel)/75.)));
        for(int i=0;i<steps;++i){
            const auto q=c.p+travel*(1./steps);
            const auto bow=q+nose*(c.speed<0?-95.:135.);
            if(!island_.water(q) || !island_.water(bow)){c.speed=0;break;}
            bool pier=false;
            for(const auto& shop:vendors)if(shop.type==Dealer::docks){
                const auto local=bow-shop.bay;
                if(local.x>1170 && local.x<6090 && std::abs(local.z-690)<255) pier=true;
            }
            if(pier){c.speed=0;break;}
            c.p=q;
        }
        const double wave=std::sin(ticks_*.29+c.p.x*.001);
        c.height=(island_.ocean(c.p)?525.:140.)-6*wave;
        c.pitch=.022*wave+.05*c.speed/maximum;
    }
    if(distance(origin_,c.p)>12000.)origin_={std::round(c.p.x),std::round(c.p.z)};
}
Point Drive::position() const {
    if(craft_)return craft_->p;
    return origin_+Point{double(std::int16_t(vehicle_.body.word(0x1e))),double(std::int16_t(vehicle_.body.word(0x22)))};
}
WheelSurface Drive::at(std::int16_t x,std::int16_t y,std::int16_t z) const {
    return island_.surface(origin_+Point{double(x),double(z)},y,bridge_position(),profile_.selected==1);
}
void Drive::select_native(const Circuit* course){
    if(course==native_)return;
    native_=course;candidates_={};bridges_={};
    if(native_){
        const auto scene=circuit_scene(rom_,native_->index);
        streaming_=extract_streaming(rom_,scene);stream_=reset_collision_stream(streaming_);
        shapes_=native_->shapes;bridges_=CourseBridges(rom_,scene,shapes_,streaming_);bridges_.reset(shapes_);
        course_flags_=scene.surface_flags;
    }else course_flags_=0;
    vehicle_.body.word(0x8a)=course_flags_;
    context_.boost_options=course_flags_;
}
bool Drive::advance_native(const Circuit& course,VehicleStepEnvironment& env,bool event){
    const auto p=position(),local=p-course.origin;
    if(std::max(std::abs(local.x),std::abs(local.z))>31200)return false;
    refresh_collision_stream(streaming_,stream_,std::int16_t(local.x),std::int16_t(local.z));
    update_collision_stream(streaming_,stream_);bridges_.advance(stream_,shapes_);
    const auto y=std::int16_t(vehicle_.body.word(0x20));
    const auto pavement=course.pavement(p,y);
    bool entrance=false;
    // Public approach ramps retain island collision right up to the original asphalt.
    if(!event)for(const auto& r:course.ramps){
        const auto delta=p-r.track_end,dir=r.outward();
        const double along=delta.x*dir.x+delta.z*dir.z;
        // Flare the junction across the original shoulder so a turning car can
        // clear the stock course barrier. The event retains the original collision.
        const double flare=std::clamp((r.edge+2800.-along)/2600.,0.,1.);
        if(along>=-1800. && along<distance(r.track_end,r.public_end)+800 &&
           std::abs(delta.x*dir.z-delta.z*dir.x)<900.+2600.*flare)entrance=true;
    }
    // The native fallback is a flat plane at the bottom of the course.
    // Sample the island verge per wheel when a car cuts an Easy Ride corner.
    const bool easy=course.index==unsigned(CourseId::easy_ride);
    // Preserve native handling on the road. As soon as one tyre straddles
    // a shoulder, sample all four contacts against the rendered triangles.
    const bool verge=easy && (!pavement || std::ranges::any_of(vehicle_.wheels,[&](const auto& wheel){
        const Point offset{double(std::int16_t(wheel.word(0x1e))),double(std::int16_t(wheel.word(0x22)))};
        return !course.pavement(origin_+offset,y);
    }));
    const bool public_road=verge || (!event && (entrance || !pavement));
    if(!public_road)for(auto& wall:nearby_walls_)translate_wall(wall,origin_-course.origin,-int(course.datum));
    if(!entrance || easy)for(auto wall:course.walls){
        if(!near_wall(local,wall))continue;
        if(easy && !event){
            const auto cut=course.wall_opening({double(wall.a.x),double(wall.a.z)},{double(wall.b.x),double(wall.b.z)});
            if(cut){
                const auto emit=[&](double lo,double hi){
                    if(hi<=lo)return;
                    const auto lerp=[](int a,int b,double t){return int(std::lround(std::lerp(a,b,t)));};
                    const auto pt=[&](double t){return Vertex{lerp(wall.a.x,wall.b.x,t),lerp(wall.a.y,wall.b.y,t),lerp(wall.a.z,wall.b.z,t)};};
                    auto part=wall;
                    part.a=pt(lo);part.b=pt(hi);
                    if(part.a.x==part.b.x && part.a.z==part.b.z)return;
                    part.top_a=lerp(wall.top_a,wall.top_b,lo);part.top_b=lerp(wall.top_a,wall.top_b,hi);
                    if(public_road)translate_wall(part,course.origin-origin_,int(course.datum));
                    nearby_walls_.push_back(part);
                };
                emit(0,cut->first);emit(cut->second,1);continue;
            }
        }
        if(public_road)translate_wall(wall,course.origin-origin_,int(course.datum));
        nearby_walls_.push_back(wall);
    }
    env.walls=nearby_walls_;env.course_shapes=shapes_;
    if(public_road){finish_collision_stream(streaming_,stream_);return false;}
    const auto translate=[&](int direction){
        const auto move=[&](auto& body){
            body.word(0x1e)+=std::uint16_t(int(origin_.x-course.origin.x)*direction);
            body.word(0x20)-=std::uint16_t(int(course.datum)*direction);
            body.word(0x22)+=std::uint16_t(int(origin_.z-course.origin.z)*direction);
        };
        move(vehicle_.body);for(auto& wheel:vehicle_.wheels)move(wheel);
    };
    translate(1);
    active_shapes_.clear();
    for(const auto command:stream_.active_command_offsets){
        const auto shape=std::ranges::find(shapes_,command,&CollisionShape::command_offset);
        if(shape!=shapes_.end())active_shapes_.push_back(*shape);
    }
    refresh_vehicle_contact_candidates(vehicle_,active_shapes_,candidates_);
    env.terrain=nullptr;env.lunar_gravity=course.index==unsigned(CourseId::lunar_outpost);
    env.kasumi_walls=course.index==unsigned(CourseId::kasumi_loop);
    env.course_shapes=shapes_;
    for(unsigned i=0;i<candidates_.size();++i)if(!candidates_[i].empty()){
        const auto it=std::ranges::find(active_shapes_,candidates_[i].front(),&CollisionShape::command_offset);
        if(it!=active_shapes_.end())env.wheel_candidates[i]=&*it;
    }
    for(unsigned half=0;half<2;++half){
        context_.damage_mode=half;
        update_player_vehicle(vehicle_,tuning_,wheels_,directions_,context_,env);
    }
    finish_collision_stream(streaming_,stream_);translate(-1);
    return true;
}
void Drive::step(std::uint16_t requested,std::optional<std::int16_t> steering,const Circuit* event,
                 const Roadside* scenery,std::span<const Motorist> traffic) {
    recovered=false;
    if(craft_){++ticks_;move_craft(requested,steering);return;}
    auto& body=vehicle_.body;
    RaceAudioOutput events;
    body.word(0x90)=body.word(0x40);
    body.word(0x42)=prepare_player_input(input_,body,requested,false,events);
    ++context_.update_phase;++ticks_;
    if(!(requested&0x400) && ticks_%4==0 && body.word(0x6a)<384)++body.word(0x6a);
    VehicleStepEnvironment env{};
    // Free roam and circuit events share this step, including after a recovery.
    env.physics=DrivingPhysics::enhanced;
    env.drift_held=(requested&drift_button)!=0;
    env.terrain=this;env.steering_q15=steering;env.player_rank=1;
    const auto previous=position();
    const auto* cell=scenery?scenery->near_car(previous):nullptr;
    nearby_walls_.clear();
    if(cell)for(auto wall:cell->walls){
        translate_wall(wall,origin_*-1.,0);
        nearby_walls_.push_back(wall);
    }
    for(const auto& car:traffic){
        if(distance(car.p,previous)>1500.)continue;
        const auto f=car.forward*car.length(),r=Point{car.forward.z,-car.forward.x}*car.width();
        const auto local=[&](Point q){return Vertex{int(std::round(q.x-origin_.x)),int(car.y+15),int(std::round(q.z-origin_.z))};};
        const std::array corners{local(car.p-f-r),local(car.p-f+r),local(car.p+f+r),local(car.p+f-r)};
        const int roof=int(car.y)-(car.type==RoadVehicle::compact?128:240);
        for(int i=0;i<4;++i)nearby_walls_.push_back({corners[i],corners[(i+1)%4],roof,roof});
    }
    const auto& easy=island_.circuits[unsigned(CourseId::easy_ride)];
    select_native(event?event:easy.clearance(previous)<3500.?&easy:island_.venue_at(previous,1000));
    // Facades and fences can extend well beyond the route bounds. A fence
    // crossing a public ramp needs an opening even outside the native road.
    if(const auto* c=native_?native_:island_.venue_at(previous,8000)){
        const auto local=previous-c->origin;
        for(auto wall:c->buildings){
            if(!near_wall(local,wall))continue;
            if(!event && std::ranges::any_of(c->ramps,[&](const Ramp& ramp){
                const auto v=ramp.outward(),q=previous-ramp.track_end;
                const double along=q.x*v.x+q.z*v.z;
                if(along<0 || along>distance(ramp.track_end,ramp.public_end) || std::abs(q.x*v.z-q.z*v.x)>800)return false;
                const auto lateral=[&](Vertex a){
                    const auto d=c->origin+Point{double(a.x),double(a.z)}-ramp.track_end;
                    return d.x*v.z-d.z*v.x;
                };
                const double a=lateral(wall.a),b=lateral(wall.b);
                return std::min(a,b)<650 && std::max(a,b)>-650;
            }))continue;
            translate_wall(wall,c->origin-origin_,int(c->datum));
            nearby_walls_.push_back(wall);
        }
    }
    env.walls=nearby_walls_;
    if(!native_ || !advance_native(*native_,env,event!=nullptr))for(unsigned half=0;half<2;++half){
        context_.damage_mode=half;
        update_player_vehicle(vehicle_,tuning_,wheels_,directions_,context_,env);
    }
    body.word(0x1c)&=std::uint16_t(~4u);
    if(cell)strike_trees(previous,cell->trees);
    const Point p=position();
    // Rebase all attachment positions together, leaving velocities and suspension untouched.
    for(auto axis:{0,2}){
        const auto offset=0x1e + 2*axis;
        const int shift=std::int16_t(body.word(offset));
        if(std::abs(shift)<12000)continue;
        (axis==0?origin_.x:origin_.z)+=shift;
        body.word(offset)=0;
        for(auto& w:vehicle_.wheels)w.word(offset)-=std::uint16_t(shift);
    }
    const int y=std::int16_t(body.word(0x20));
    // Check the deck after both substeps, before promoting a new recovery point.
    // Other circuits may have legitimate stacked decks or moving bridges.
    if(native_ && native_->index==unsigned(CourseId::easy_ride)){
        const auto deck=native_->pavement(p,y);
        if(deck && y>deck->y+90){recover();return;}
    }
    if((island_.water(p) && y>230 && (island_.tunnel_cut(p)<1 || island_.surface(p,y,bridge_position(),true).dirt)) || body.word(0x82)>=512){recover();return;}
    if(!island_.water(p) && body.word(0x44)<4 && ticks_%hz==0 && (std::abs(p.x)>2200 || p.z<4000 || p.z>9000)){
        const auto surface=island_.surface(p,y,bridge_position(),true);
        if(!surface.dirt){safe_=p;safe_yaw_=body.word(0x24);safe_height_=surface.y;}
    }
}
bool Session::start(Event e) {
    if(active || race)return false;
    if(!profile.unlocked(e)){notice=profile.requirement(e);return false;}
    active=e;elapsed=gate=0;notice=event_names[e];return true;
}
bool Session::enter_circuit(unsigned id,Drive& drive) {
    if(active || race || island.parking_at(drive.position())!=id)return false;
    if(!drive.stopped()){notice="Park in the marked bay to race";return false;}
    return grid_party(id,drive,0);
}
bool Session::grid_party(unsigned id,Drive& drive,unsigned seat){
    if(active || race || id>=circuit_count || seat>=Party::slots)return false;
    const auto& c=island.circuits[id];
    if(profile.level()<c.required_level()){notice="Race unlocks at level "+std::to_string(c.required_level());return false;}
    const auto grid=c.grid[seat];
    drive.spawn(grid.p,grid.yaw,int(std::round(grid.y)));
    drive.recovered=false;
    finished_circuit=0;
    race.emplace(island,c);race->seat=seat;race->place=seat+1;notice.clear();return true;
}
DriverState Session::snapshot(const Drive& d) const{
    const auto p=d.position();
    const auto& body=d.vehicle().body;
    // rival() expects the road height under the chassis.
    DriverState state{int(p.x),int(std::int16_t(body.word(0x20)))+70,int(p.z),int(body.word(0x24)),profile.selected};
    if(d.craft()){
        state.y=int(d.craft()->height);state.model=int(d.craft()->item);
        state.yaw=std::uint16_t(int(-std::remainder(d.craft()->yaw,6.28318530718)*65536./6.28318530718));
    }
    if(race){state.event=int(site_count+race->id);state.progress=std::max(0,int(race->progress));}
    if(active)state.event=int(ferry)+int(*active);
    state.level=int(profile.level());
    state.bridge=int(d.bridge_clock());state.finished=int(finished_circuit);
    for(unsigned i=0;i<event_count;++i)if(profile.unlocked(Event(i)))state.challenges|=1<<i;
    return state;
}
void Session::peers(const Party& party){
    if(!race)return;
    for(unsigned i=0;i<3;++i){
        const auto seat=i+1==race->seat?0:i+1;
        const auto& other=party.drivers[seat];
        auto& peer=race->guests[i];
        if(!party.online() || !other.level){peer={};continue;}
        if(peer.level && race->ticks && other.finished==int(site_count+race->id)){
            race->rival_progress[i]=2.*island.circuits[race->id].length+1;
        }else if(other.event==int(site_count+race->id) && other.model<3){
            peer=other;
            race->rival_progress[i]=std::min(double(peer.progress),island.circuits[race->id].length*2.);
        }else if(!race->ticks){
            const auto at=island.circuits[race->id].grid[seat];
            peer={int(at.p.x),int(at.y),int(at.p.z),int(at.yaw),other.model<3?other.model:0};
            peer.level=other.level;
        }else peer={};
    }
}
namespace {
double dot(Point a,Point b){return a.x*b.x+a.z*b.z;}
// Find the intersection of this movement with the finite line through the gate.
bool crosses(Point previous,Point current,Point gate,Point forward,double width,bool either=false){
    const double a=dot(previous-gate,forward),b=dot(current-gate,forward);
    if(!(a<=0 && b>0) && !(either && a>=0 && b<0))return false;
    return distance(previous+(current-previous)*(a/(a-b)),gate)<=width;
}
}
CircuitRace::CircuitRace(const Island& island,const Circuit& c):id(c.index){
    for(unsigned i=0;i<rival_start.size();++i){
        double nearest=std::numeric_limits<double>::infinity();
        for(unsigned j=0;j<c.count;++j){
            const auto& s=island.roads[c.first+j];
            const auto tangent=s.b-s.a,offset=c.grid[i+1].p-s.a;
            const double t=std::clamp(dot(offset,tangent)/dot(tangent,tangent),0.,1.);
            const double d=distance(s.a+tangent*t,c.grid[i+1].p);
            if(d>=nearest)continue;
            nearest=d;rival_start[i]=s.chainage+t*distance(s.a,s.b);
        }
        if(rival_start[i]>c.length*.5)rival_start[i]-=c.length;
    }
    rival_progress=rival_start;
}
TrackPose CircuitRace::opponent(const Island& island,unsigned slot) const {
    if(guests.at(slot).level)return guests[slot].pose();
    constexpr double lanes[]{270,-230,90};
    const auto& c=island.circuits[id];
    if(!ticks)return c.grid.at(slot+1);
    const auto& start=c.grid.at(slot+1);
    auto pose=island.on_circuit(id,rival_progress.at(slot),lanes[slot]);
    const double t=std::clamp((rival_progress[slot]-rival_start[slot])/1800.,0.,1.);
    const auto lane=island.on_circuit(id,rival_start[slot],lanes[slot]);
    pose.p=pose.p+(start.p-lane.p)*(1.-t);
    pose.y+=(start.y-lane.y)*(1.-t);
    pose.yaw=start.yaw+std::int16_t(std::int16_t(pose.yaw-start.yaw)*t);
    return pose;
}
bool CircuitRace::step(Drive& drive,const Island& island,Point previous) {
    if(finished)return false;
    if(countdown){--countdown;return false;}
    const auto& c=island.circuits[id];
    ++ticks;
    const auto p=drive.position();
    for(unsigned i=0;i<rival_progress.size();++i){
        if(guests[i].level)continue;
        const auto now=island.on_circuit(id,rival_progress[i]);
        const auto ahead=island.on_circuit(id,rival_progress[i]+1200.);
        const double turn=std::abs(int(std::int16_t(ahead.yaw-now.yaw)))/32768.;
        const double target=(159.+i*32.+(c.required_level()-1)*13.)/(1.+turn*2.8);
        rival_speed[i]+=std::clamp(target-rival_speed[i],-14.,8.);
        rival_progress[i]=std::min(2*c.length+400.,rival_progress[i]+rival_speed[i]);
    }
    for(const auto& r:c.ramps)if(crosses(previous,p,r.barrier(),r.outward(),670,true)){
        const auto yaw=drive.vehicle().body.word(0x24);
        const auto h=island.surface(previous,std::int16_t(drive.vehicle().body.word(0x20)),drive.bridge_position(),true).y;
        drive.spawn(previous,yaw,h);
        return false;
    }
    while(passed<2*c.count){
        const auto& s=island.roads[c.first+passed%c.count];
        const auto v=s.b-s.a;
        const Point forward{s.side_b.z,-s.side_b.x};
        const double len=distance(s.a,s.b);
        const double along=std::clamp(dot(p-s.a,v)/len,0.,len);
        progress=(passed/c.count)*c.length+s.chainage+along;
        if(!crosses(previous,p,s.b,forward,s.gate_width+250.) ||
           std::abs(std::int16_t(drive.vehicle().body.word(0x20))-island.deck(s.b,s,1))>1500)break;
        ++passed;
    }
    finished=passed==2*c.count;
    if(finished)progress=2*c.length;
    place=1;
    for(unsigned i=0;i<rival_progress.size();++i){
        // Compare drivers at the precision sent over LAN. Grid order breaks
        // ties, including while both cars are still behind the start line.
        const auto other_seat=i+1==seat?0:i+1;
        const double other=rival_progress[i];
        if(other>progress || (!finished && guests[i].level && int(other)==int(progress) && other_seat<seat))
            ++place;
    }
    return finished;
}
void Session::announce_unlocks(const Profile& before){
    std::string message;
    if(before.level()!=profile.level()){
        message="Lv "+std::to_string(profile.level())+" races open";
        if(before.level()<2 && profile.level()>=2)message+=" + Docks";
        if(before.level()<4 && profile.level()>=4)message+=" + Airport";
        if(before.level()<8 && profile.level()>=8)message+=" + Solar Tern";
    }
    for(auto e:{star_run,downhill,island_run})if(!before.unlocked(e) && profile.unlocked(e)){
        message+=(message.empty()?"Unlocked: ":" + ");message+=event_names[e];
    }
    if(!message.empty()){unlock_notice=message;unlock_ticks=8*hz;}
}
bool Session::advance_race(Drive& drive,Point previous) {
    if(!race)return false;
    if(race->finished){
        if(++race->finish_ticks>=CircuitRace::celebration)race.reset();
        return false;
    }
    if(!race->step(drive,island,previous))return false;
    const auto before=profile;
    const unsigned rank=race->place,xp=profile.xp;
    const int credits=profile.credits;
    profile.finish_circuit(race->id,race->ticks,rank);
    finished_circuit=site_count+race->id;
    constexpr const char* places[]{"1st","2nd","3rd","4th"};
    notice=std::string(places[rank-1])+"   +"+std::to_string(profile.credits-credits)+" Bux   +"+
        std::to_string(profile.xp-xp)+" XP";
    announce_unlocks(before);
    return true;
}
void Session::reset(Drive& drive){
    if(race){
        if(race->finished)return;
        const auto& c=island.circuits[race->id];
        // Rejoin at the last earned gate, never across the next lap or at a
        // geographically close crossing on another part of the circuit.
        auto pose=c.grid[race->seat];
        if(race->passed){
            const auto& leg=island.roads[c.first+race->passed%c.count];
            pose=island.on_circuit(c.index,leg.chainage);
            race->progress=(race->passed/c.count)*c.length+leg.chainage;
        }else race->progress=0;
        drive.spawn(pose.p,pose.yaw,int(std::round(pose.y)));
        race->countdown=3*hz;
    }else if(active){
        const auto p=gate?island.gates[*active][gate-1]:island.sites[ferry+unsigned(*active)];
        const auto route=island.route(p,target());
        const auto ahead=std::ranges::find_if(route,[&](Point q){return distance(p,q)>200;});
        const auto v=(ahead==route.end()?target():*ahead)-p;
        drive.spawn(p,std::uint16_t(int(-std::atan2(v.x,v.z)*65536./6.28318530718)));
        restart_ticks=3*hz;
    }else{
        if(!drive.recovered)drive.recover();
        notice="Back on the road";
    }
    drive.recovered=false;
}
void Session::cancel(){race.reset();active.reset();gate=elapsed=restart_ticks=0;notice="Free drive";}
Point Session::target() const {return island.gates.at(active.value()).at(gate);}
bool Session::collect(const Drive& drive,Point previous){
    if(race || active || (drive.craft() && drive.craft()->flying()))return false;
    const auto movement=drive.position()-previous;
    for(unsigned i=0;i<pickups.size();++i){
        if(profile.collected(i))continue;
        const auto& item=pickups[i];
        const auto v=item.p-previous;
        const double t=std::clamp(dot(v,movement)/std::max(1.,dot(movement,movement)),0.,1.);
        if(distance(previous+movement*t,item.p)>460. || island.water(item.p)!=bool(drive.craft()))continue;
        const bool ring=item.kind==Find::ring;
        const double height=island.ground(item.p)-std::int16_t(drive.vehicle().body.word(0x20));
        if(!drive.craft() && (ring?(height<370. || height>1260.):std::abs(height)>500.))continue;
        const auto before=profile;
        profile.found|=1u<<i;
        profile.credits=std::min(1000000000,profile.credits+item.reward());
        profile.xp=std::min(xp_cap,profile.xp+20);
        const char* name=ring?"Air ring":item.kind==Find::coin?"Coin":"Gem";
        notice=std::string(name)+" +"+std::to_string(item.reward())+" Bux  +"+std::to_string(profile.xp-before.xp)+" XP";
        announce_unlocks(before);return true;
    }
    return false;
}
bool Session::tick(Point p) {
    bool changed=false;
    if(unlock_ticks)--unlock_ticks;
    if(restart_ticks){--restart_ticks;return false;}
    if(const auto site=island.nearest_site(p,5800);site && !(profile.discovered&(1<<*site))){
        const bool overlook=*site>=harbor_view;
        if(!overlook || (!race && !active && distance(p,island.sites[*site])<1500.)){
            const auto before=profile;
            profile.discovered|=1<<*site;changed=true;
            if(overlook){
                profile.xp=std::min(xp_cap,profile.xp+overlook_xp);
                notice=std::string(site_names[*site])+"   +"+std::to_string(profile.xp-before.xp)+" XP";
                announce_unlocks(before);
            }
        }
    }
    if(!active)return changed;
    ++elapsed;
    if(elapsed>=max_ticks || (*active==ferry_dash && elapsed>hz*ferry_seconds)){
        cancel();notice="Time up - return to the start to retry";return changed;
    }
    if(distance(p,target())>1300)return changed;
    if(++gate<island.gates[*active].size()){notice=*active==star_run?"Star collected":"Checkpoint";return changed;}
    const auto before=profile;
    const auto xp=profile.xp;
    const int prize=profile.reward(*active,elapsed);
    notice="Finish  +"+std::to_string(prize)+" Bux   +"+std::to_string(profile.xp-xp)+" XP";
    announce_unlocks(before);
    active.reset();return true;
}
}
