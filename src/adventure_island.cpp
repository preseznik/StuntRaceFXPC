#include "srf/adventure.hpp"
#include <queue>
#include "srf/local_race.hpp"
#include <algorithm>
#include <cmath>
#include <limits>
#include <numbers>
#include "srf/world.hpp"
#include "srf/rock_field.hpp"

namespace srf::adventure {
namespace {
constexpr double cell=24000;
Point unit(Point v) {return v*(1./std::max(1.,std::hypot(v.x,v.z)));}
int bin(double v) {return int(std::floor(v/cell));}
double squared(Point p) {return p.x*p.x+p.z*p.z;}
double separation(Point p,Point a,Point b) {
    const Point d=b-a,v=p-a;
    return squared(v-d*std::clamp((v.x*d.x+v.z*d.z)/squared(d),0.,1.));
}
double finish_ribbon(std::vector<Segment>& roads,std::size_t first,bool closed) {
    double chainage=0;
    for(auto i=first;i<roads.size();++i){
        auto& s=roads[i];
        const auto v=unit(s.b-s.a);
        s.side_a=s.side_b={-v.z,v.x};
        s.chainage=chainage;
        chainage+=distance(s.a,s.b);
    }
    for(auto i=first+(closed?0:1);i<roads.size();++i){
        auto& previous=roads[i==first?roads.size()-1:i-1];
        const auto a=previous.side_b,b=roads[i].side_a;
        previous.side_b=roads[i].side_a=(a+b)*(1./std::max(.25,1.+a.x*b.x+a.z*b.z));
    }
    return chainage;
}
struct Placement {std::string_view key;Point center;};
struct Hub {std::string_view key;Point center;};
#include "adventure_regional_map.inc"

constexpr unsigned char relief[] {
#include "adventure_relief.inc"
};
constexpr int atlas_w=384,atlas_h=256,stride=13;
static_assert(sizeof(relief)==atlas_w*atlas_h*stride);
struct AtlasSample {
    int index,next_row,next_col;
    double u,v;
    explicit AtlasSample(Point p){
        const auto uv=to_atlas(p);
        const auto x=std::clamp((uv.x-2)/4,0.,double(atlas_w-1));
        const auto z=std::clamp((uv.z-2)/4,0.,double(atlas_h-1));
        const int col=int(x),row=int(z);
        index=(row*atlas_w+col)*stride;
        next_col=col+1<atlas_w?stride:0;next_row=row+1<atlas_h?atlas_w*stride:0;
        u=x-col;v=z-row;
    }
    double get(unsigned channel) const {
        const auto* a=relief+index+channel;
        return std::lerp(std::lerp(double(*a),double(a[next_col]),u),
                         std::lerp(double(a[next_row]),double(a[next_row+next_col]),u),v);
    }
};

}
double distance(Point a,Point b) {return std::hypot(a.x-b.x,a.z-b.z);}
namespace {
constexpr std::array<std::wstring_view,3> bonus_names{L"Novice Bonus Trax",L"Expert Bonus Trax",L"Master Bonus Trax"};
}
unsigned local_scene_index(unsigned id){
    const unsigned local=id-main_circuit_count;
    if(local>=8)throw std::out_of_range("Unknown island circuit");
    return local<battle_courses.size()?battle_courses[local].index:
        local==7?practice_course.index:20+local-unsigned(battle_courses.size());
}
Scene circuit_scene(const Rom& rom,unsigned id){
    if(id<main_circuit_count)return extract_course_scene(rom,static_cast<CourseId>(id));
    const auto entry=rom.slice(Rom::lorom_offset(0x03f4a5)+3*local_scene_index(id),3);
    return extract_scene(rom,Rom::lorom_offset(entry[0]|entry[1]<<8|entry[2]<<16));
}
std::wstring circuit_title(unsigned id){
    if(id<main_circuit_count){
        const auto title=course_definition(static_cast<CourseId>(id)).name;
        return {title.begin(),title.end()};
    }
    const unsigned local=id-main_circuit_count;
    if(local<battle_courses.size())return std::wstring(battle_courses[local].name);
    if(local==7)return std::wstring(practice_course.name);
    return std::wstring(bonus_names.at(local-battle_courses.size()));
}
std::uint32_t pack_pin(Point p){
    const auto uv=to_atlas(p);
    const auto x=std::lround(std::clamp(uv.x,0.,1536.)*32);
    const auto z=std::lround(std::clamp(uv.z,0.,1024.)*32);
    return std::uint32_t(x+1) | (std::uint32_t(z+1)<<16);
}
std::optional<Point> unpack_pin(std::uint32_t pin){
    const unsigned x=pin&65535,z=pin>>16;
    if(!x || !z || x>1536*32+1 || z>1024*32+1)return {};
    return from_atlas({(x-1)/32.,(z-1)/32.});
}
Island::Island(const Rom& rom) {
    add_venues(rom);
    // Keep the ferry sprint local to the moving bridge. The other skill routes
    // use actual junctions along the logging descent and coastal highway.
    sites={from_atlas({160,805}),ferry_course.start,from_atlas({203,496}),from_atlas({385,348}),
           from_atlas({577,849}),from_atlas({332,797}),from_atlas({887,716}),from_atlas({1062,265}),
           train_course.start,jet_course.start,from_atlas({487,195}),from_atlas({357,802}),
           from_atlas({596,212}),from_atlas({1253,222}),from_atlas({911,735}),
           from_atlas({445,820}),from_atlas({1248,704}),
           Point{0,15500},Point{0,10100},from_atlas({166,802.5}),
           from_atlas({626,839}),from_atlas({678,383}),from_atlas({574,192}),
           from_atlas({1284,221}),from_atlas({1030,561})};
    for(auto e:{ferry_dash,jet_dash})gates[e]={challenge(e).finish};
    for(double f:rail_crossings)gates[train_dash].push_back(train_course.start+(train_course.finish-train_course.start)*f);
    gates[star_run]={from_atlas({198,525}),from_atlas({217,550}),from_atlas({244,563}),from_atlas({261,577})};
    gates[downhill]={from_atlas({365,368}),from_atlas({370,379}),from_atlas({349,390}),from_atlas({321,390})};
    gates[island_run]={sites[garage]};
    for(unsigned i=0;i<roads.size();++i) {
        auto& s=roads[i];
        if(s.road==parkway || s.road==highway || s.road==logging){
            const auto width=[&](Point p){
                const auto weights=biome_weights(p);
                return 780.+260.*weights[kasumi]-95.*weights[whitecap]
                    -(s.road==logging?185.*weights[kings_wood]:0.);
            };
            s.width_a=width(s.a);s.width_b=width(s.b);s.width=std::max(s.width_a,s.width_b);
        }
    }
    connect_roads();
    for(unsigned i=0;i<roads.size();++i){
        auto& s=roads[i];
        if(s.width_a)s.width=std::max(s.width_a,s.width_b);
        // Discovery survives reordering or reversing roads in a content update.
        if(s.venue<0){
            const auto a=pack_pin(s.a),b=pack_pin(s.b);
            s.discovery_key=(std::uint64_t(std::min(a,b))<<32)|std::max(a,b);
        }
        if(s.road==tunnel){
            if(i==0 || roads[i-1].road!=tunnel)tunnel_portals_.emplace_back(s.a,s.b);
            tunnel_portals_.back().second=s.b;
            for(int x=bin(std::min(s.a.x,s.b.x)-4900);x<=bin(std::max(s.a.x,s.b.x)+4900);++x)
                for(int z=bin(std::min(s.a.z,s.b.z)-4900);z<=bin(std::max(s.a.z,s.b.z)+4900);++z)
                    tunnel_cells_[{x,z}].push_back(i);
        }
        const double verge=s.width+2600.;
        for(int x=bin(std::min(s.a.x,s.b.x)-verge);x<=bin(std::max(s.a.x,s.b.x)+verge);++x)
            for(int z=bin(std::min(s.a.z,s.b.z)-verge);z<=bin(std::max(s.a.z,s.b.z)+verge);++z)
                cells_[{x,z}].push_back(i);
    }
    road_grades_.reserve(roads.size());
    for(const auto& road:roads)
        road_grades_.push_back({natural_height(road.a),natural_height(road.b)});
    // Place scenes once in island coordinates. The same roadside clearing
    // must be chosen by cars approaching from opposite streaming origins.
    for(unsigned i=0;i<roads.size();++i){
        const auto& road=roads[i];
        if(road.venue>=0 || (road.road!=parkway && road.road!=logging && road.road!=highway))continue;
        const auto along=unit(road.b-road.a);
        const auto seed=i*2654435761u;
        const auto p=(road.a+road.b)*.5+Point{along.z,-along.x}*((seed&1?-1.:1.)*(road.width+2400.));
        if(std::ranges::any_of(activity,[&](const auto& a){return distance(a.p,p)<36500.;}))continue;
        if(water(p) || road_clearance(p)<1850 || nearest_site(p,9000) || venue_at(p,9500) ||
           distance(p,jet_course.start+Point{0,27000})<38000 || distance(p,train_course.finish)<56000 ||
           distance(p,cinder_vent)<23500 || distance(p,falls_channel)<10500 ||
           std::ranges::any_of(arenas,[&](const auto& a){return distance(p,a.center)<28000;}) ||
           std::ranges::any_of(homes,[&](const auto& h){return distance(p,h.bay())<8000;}) ||
           std::ranges::any_of(vendors,[&](const auto& v){return distance(p,v.bay)<8000;}) ||
           std::ranges::any_of(pickups,[&](const auto& v){return distance(p,v.p)<6500;}))continue;
        bool clear=true;
        for(auto offset:{Point{1700,0},Point{-1700,0},Point{0,1700},Point{0,-1700}})
            if(water(p+offset) || std::abs(ground(p+offset)-ground(p))>210.)clear=false;
        if(!clear)continue;
        const auto region=district(p);
        using A=RoadActivity;
        const bool town=region==kasumi || region==harbor_sound || region==lower_vale;
        const auto pick=seed%5;
        const auto kind=pick==0?A::works:pick<=(town?3:1)?A::market:A::wildlife;
        activity.push_back({kind,p,along,region,seed});
    }
    // Grade the presentation mesh after the island roads and their approaches exist.
    for(auto& c:circuits)for(auto& v:c.landscape.samples)
        v.y=float(approach_ground(c.origin+Point{v.x,v.z},c.datum+v.y));
    // Sample the same drivable centerline for guidance, gates and opponents.
    constexpr Point ends[]{{445,820},{1016,747},{1175,235},{596,212},{1315,756},
                           {570,218},{1180,242},{1016,747},{332,797},{1315,756}};
    static_assert(std::size(ends)==sprint_count+missions.size());
    for(unsigned i=0;i<sprints.size();++i){
        auto& run=sprints[i];
        const auto event=i<sprint_count?sprint_events[i]:missions[i-sprint_count];
        run.path=route(sites[ferry+unsigned(event)],from_atlas(ends[i]));
        if(run.path.size()<2)throw std::runtime_error("Disconnected sprint course");
        run.distances.push_back(0);
        for(unsigned j=1;j<run.path.size();++j)
            run.distances.push_back(run.length()+distance(run.path[j-1],run.path[j]));
        // Space gates clear of the tight turns at circuit entrances.
        const int count=event==grand_tour?46:event==snow_rally?11:8;
        for(int j=1;j<=count;++j)gates[event].push_back(run.at(run.length()*j/count));
    }
}
TrackPose Island::patrol(Event event,unsigned tick) const {
    // Loop along the first stretch of the challenge. The shared clock survives streaming.
    const auto period=(event==shore_rival?28u:22u)*hz;
    const auto t=tick%period;
    const auto phase=t*6.28318530718/period;
    const auto along=16000.*(1.-std::cos(phase));
    auto pose=on_sprint(event,along,260.*std::sin(phase));
    if(t>=period/2)pose.yaw+=32768;
    return pose;
}
Point SprintRoute::at(double along) const {
    auto i=std::clamp<std::size_t>(std::upper_bound(distances.begin(),distances.end(),along)-distances.begin(),1,path.size()-1);
    return path[i-1]+(path[i]-path[i-1])*((along-distances[i-1])/(distances[i]-distances[i-1]));
}
TrackPose Island::on_sprint(Event e,double along,double lateral) const {
    const auto& run=sprints.at(sprint_index(e));
    const auto dir=unit(run.at(along+220)-run.at(along-220));
    const auto p=run.at(along)+Point{dir.z,-dir.x}*lateral;
    // A race line across water runs on the bridge. Starting a wheel query
    // down on the seabed selects the underpass instead of the road deck.
    const auto y=water(p)?land_height(p):ground(p);
    return {p,double(surface(p,y-70,1,true).y),std::uint16_t(int(-std::atan2(dir.x,dir.z)*65536./6.28318530718))};
}
// A crossing is a turn only when the two carriageways share an endpoint.
// Keeping the network in the island also keeps the map and wheel geometry in sync.
void Island::connect_roads(){
    std::map<std::pair<long,long>,std::vector<unsigned>> keys;
    const auto node=[&](Point p,double height){
        auto& column=keys[{std::lround(p.x),std::lround(p.z)}];
        for(auto id:column)if(std::abs(nodes_[id].height-height)<200.)return id;
        const auto id=unsigned(nodes_.size());
        column.push_back(id);nodes_.push_back({p,height,{}});
        return id;
    };
    for(unsigned i=0;i<roads.size();++i){
        const auto& road=roads[i];
        const auto a=node(road.a,deck(road.a,road,1)),b=node(road.b,deck(road.b,road,1));
        endpoints_.push_back({a,b});nodes_[a].incident.push_back(i);nodes_[b].incident.push_back(i);
    }
    for(const auto& n:nodes_){
        constexpr double circle_radius=2050.;
        const bool turning_circle=n.incident.size()==1 && distance(n.p,homes[2].exit)<1.;
        if(n.incident.size()<2 && !turning_circle)continue;
        if(std::ranges::any_of(n.incident,[&](unsigned i){return roads[i].venue>=0 || roads[i].road==bridge;}))continue;
        const auto at_start=[&](const Segment& s){return distance(n.p,s.a)<1.;};
        if(n.incident.size()==2){
            auto& a=roads[n.incident[0]];auto& b=roads[n.incident[1]];
            const bool start_a=at_start(a),start_b=at_start(b);
            if(!start_a && start_b && b.chainage!=0 && n.incident[1]==n.incident[0]+1)continue;
            const auto v=unit((start_a?a.b:a.a)-n.p),w=unit((start_b?b.b:b.a)-n.p);
            const Point normal_a{-v.z,v.x},normal_b{w.z,-w.x};
            const double k=1.+normal_a.x*normal_b.x+normal_a.z*normal_b.z;
            if(k<.35)continue;
            const auto miter=(normal_a+normal_b)*(1./k);
            const double width=.5*(a.half_width(start_a?0:1)+b.half_width(start_b?0:1));
            const auto join=[&](Segment& s,bool start,Point side){
                if(!s.width_a)s.width_a=s.width_b=s.width;
                (start?s.width_a:s.width_b)=width;
                (start?s.side_a:s.side_b)=side;
            };
            join(a,start_a,miter*(start_a?1.:-1.));join(b,start_b,miter*(start_b?-1.:1.));
        }else{
            // Trim only the drawn ribbon. Navigation and wheel contacts still
            // extend to the shared node, including the middle of each turn.
            auto roads_at_node=n.incident;
            std::ranges::sort(roads_at_node,{},[&](unsigned i){
                const auto& s=roads[i];
                const auto d=(at_start(s)?s.b:s.a)-n.p;
                return std::atan2(d.z,d.x);
            });
            const auto edge=[&](unsigned i,double sign){
                auto& s=roads[i];
                const double length=distance(s.a,s.b);
                const double cut=turning_circle?std::sqrt(circle_radius*circle_radius-s.width*s.width):
                    std::min(.9*length,2.5*s.width);
                const bool start=at_start(s);
                (start?s.trim_a:s.trim_b)=cut;
                const double t=(start?cut:length-cut)/length;
                const auto side=s.side_a+(s.side_b-s.side_a)*t;
                const auto normal=unit(side)*(start?sign:-sign);
                const auto p=s.a+(s.b-s.a)*t+side*((start?sign:-sign)*s.half_width(t));
                return std::pair{p,normal};
            };
            auto& junction=junctions.emplace_back();
            junction.p=n.p;
            auto previous=roads_at_node.back();
            for(auto i:roads_at_node){
                const auto [a,na]=edge(previous,1);
                const auto [b,nb]=edge(i,-1);
                const double reach=std::min(520.,distance(a,b)*.38);
                const auto ca=a+Point{-na.z,na.x}*reach,cb=b+Point{nb.z,-nb.x}*reach;
                auto& arm=junction.arms.emplace_back();arm.road=i;
                arm.corner.resize(turning_circle?33:7);
                for(unsigned k=0;k<arm.corner.size();++k){
                    const double t=double(k)/(arm.corner.size()-1),u=1.-t;
                    if(turning_circle){
                        // Leave the street mouth open and share both curb endpoints with it.
                        const double start=std::atan2(a.z-n.p.z,a.x-n.p.x);
                        const double sweep=2*(std::numbers::pi-std::asin(roads[i].width/circle_radius));
                        arm.corner[k]=n.p+Point{std::cos(start+t*sweep),std::sin(start+t*sweep)}*circle_radius;
                    }else arm.corner[k]=a*(u*u*u)+ca*(3*u*u*t)+cb*(3*u*t*t)+b*(t*t*t);
                }
                arm.corner.front()=a;arm.corner.back()=b;
                previous=i;
            }
        }
    }
}

#include "adventure_traffic.inc"

bool Junction::contains(Point q) const {
    if(std::abs(q.x-p.x)>3600 || std::abs(q.z-p.z)>3600)return false;
    bool inside=false;
    auto a=arms.back().corner.back();
    for(const auto& arm:arms)for(auto b:arm.corner){
        if((a.z>q.z)!=(b.z>q.z) && q.x<a.x+(b.x-a.x)*(q.z-a.z)/(b.z-a.z))inside=!inside;
        a=b;
    }
    return inside;
}

std::vector<Point> Island::route(Point from,Point to,std::optional<double> from_y) const{
    struct Snap {unsigned edge;Point p;};
    const auto snap=[&](Point p,std::optional<double> height){
        double best=std::numeric_limits<double>::infinity();Snap result{};
        for(unsigned i=0;i<roads.size();++i){
            const auto& s=roads[i];const auto v=s.b-s.a,d=p-s.a;
            const auto q=s.a+v*std::clamp((v.x*d.x+v.z*d.z)/squared(v),0.,1.);
            double cost=squared(q-p);
            if(cost>=best)continue;
            if(height){const double dy=deck(q,s,1)-*height;cost+=dy*dy;}
            if(cost<best){best=cost;result={i,q};}
        }
        return result;
    };
    const auto start=snap(from,from_y),end=snap(to,{});
    std::vector<Point> path{from};
    const auto append=[&](Point p){if(distance(path.back(),p)>.01)path.push_back(p);};
    append(start.p);
    if(start.edge!=end.edge){
        const unsigned none=unsigned(nodes_.size());
        std::vector<double> costs(none,std::numeric_limits<double>::infinity());
        std::vector<unsigned> previous(none,none);
        using Visit=std::pair<double,unsigned>;
        std::priority_queue<Visit,std::vector<Visit>,std::greater<Visit>> pending;
        for(auto id:endpoints_[start.edge]){costs[id]=distance(start.p,nodes_[id].p);pending.emplace(costs[id],id);}
        unsigned last=none;double best=std::numeric_limits<double>::infinity();
        while(!pending.empty()){
            const auto [cost,id]=pending.top();pending.pop();
            if(cost>=best)break;
            if(cost!=costs[id])continue;
            if(id==endpoints_[end.edge][0] || id==endpoints_[end.edge][1]){
                const double total=cost+distance(nodes_[id].p,end.p);
                if(total<best){best=total;last=id;}
            }
            for(auto i:nodes_[id].incident){
                const auto [a,b]=endpoints_[i];const auto next=a==id?b:a;
                const auto total=cost+distance(roads[i].a,roads[i].b);
                if(total>=costs[next])continue;
                costs[next]=total;previous[next]=id;pending.emplace(total,next);
            }
        }
        if(last==none)return {};
        std::vector<Point> reverse;
        for(auto id=last;id!=none;id=previous[id])reverse.push_back(nodes_[id].p);
        for(auto it=reverse.rbegin();it!=reverse.rend();++it)append(*it);
    }
    append(end.p);append(to);
    return path;
}
std::array<CourseWall,3> Island::exit_barriers(const Ramp& r) const {
    const auto f=r.outward(),side=Point{-f.z,f.x}*r.barrier_half_width();
    const auto foot=[&](Point p){
        return Vertex{int(std::lround(p.x)),int(std::lround(deck(p,access_road,1.))),int(std::lround(p.z))};
    };
    const auto wall=[&](Point a,Point b,int height){
        const auto start=foot(a),end=foot(b);
        return CourseWall{start,end,start.y-height,end.y-height};
    };
    // Flare the ends toward approaching cars so contact with the board cannot
    // slide a car off its end and steer it onto the public road.
    const auto mouth=r.barrier()-f*720.;
    return {wall(r.barrier()-side,r.barrier()+side,175),
            wall(mouth-side*1.25,r.barrier()-side,175),
            wall(mouth+side*1.25,r.barrier()+side,175)};
}
Point Circuit::parking() const {
    const auto& ramp=ramps.front();
    return ramp.track_end+ramp.outward()*(ramp.edge+1800.);
}
void Island::add_venues(const Rom& rom){
    std::map<std::string_view,Point> centers;
    std::map<std::string_view,unsigned> loops;
    for(const auto& h:hubs)centers[h.key]=from_atlas(h.center);
    for(const auto& v:venues)centers[v.key]=from_atlas(v.center);
    for(unsigned i=0;i<circuits.size();++i){
        auto& c=circuits[i];c.index=i;
        const auto& v=venues[i];loops[v.key]=i;
        const auto scene=circuit_scene(rom,i);
        const auto center=from_atlas(v.center);
        const AtlasSample terrain(center);
        c.import(rom,scene,center,-4*(terrain.get(0)+256*terrain.get(1)));
        c.first=unsigned(roads.size());
        for(unsigned j=0;j<scene.points.size();++j){
            const auto& a=scene.points[j].position;const auto& b=scene.points[(j+1)%scene.points.size()].position;
            Segment s{c.origin+Point{double(a.x),double(a.z)},c.origin+Point{double(b.x),double(b.z)},circuit_road,650};
            if(distance(s.a,s.b)<1.)continue;
            // Navigation and lap gates only. The original course owns the road underneath.
            s.venue=int(i);s.lift_a=-a.y;s.lift_b=-b.y;roads.push_back(s);
        }
        c.count=unsigned(roads.size())-c.first;
        c.length=finish_ribbon(roads,c.first,true);
        // The ideal line misses the cost of the ravine jumps and Kasumi's
        // hairpins. Calibrate these two against clean Coupé laps.
        if(i==unsigned(CourseId::big_ravine))c.rival_pace=.91;
        if(i==unsigned(CourseId::kasumi_loop))c.rival_pace=.72;
        if(i==test_run){
            // Test Run has no steering nodes between gates 1 and 2. Follow the
            // paved S instead of crossing the infield. Keep both timing lines.
            const auto& gap=roads[c.first+1];
            const Point line[]{gap.a,c.origin+Point{-9900,1792},c.origin+Point{-7700,900},
                c.origin+Point{-6900,-1200},c.origin+Point{-6900,-4600},c.origin+Point{-5100,-6350},
                c.origin+Point{-800,-6800},c.origin+Point{1200,-8200},c.origin+Point{1792,-10300},gap.b};
            for(unsigned j=1;j<std::size(line);++j){
                auto& leg=practice_line_.emplace_back(line[j-1],line[j],circuit_road,gap.width);
                leg.venue=int(i);
            }
            const double paved=finish_ribbon(practice_line_,0,false);
            const double direct=distance(gap.a,gap.b);
            practice_scale_=paved/direct;
            c.rival_pace=c.length/(c.length+paved-direct);
            practice_line_.front().side_a=gap.side_a;
            practice_line_.back().side_b=gap.side_b;
        }
        // The waypoint is an AI target. A timing gate spans the road on both sides.
        for(unsigned j=0;j<c.count;++j){
            auto& leg=roads[c.first+j];
            const double gate_y=c.datum-leg.lift_b;
            const auto pavement=c.pavement(leg.b,gate_y);
            leg.gate_off_pavement=(!pavement || std::abs(pavement->y-gate_y)>1200.) && !c.on_bridge(leg.b,gate_y);
            const auto across=unit(leg.side_b);
            for(double side:{-1.,1.}){
                double width=0.;
                for(double d=0.;d<=6500.;d+=128.){
                    const auto p=leg.b+across*(side*d);
                    const auto hit=c.pavement(p,gate_y,true);
                    if((hit && std::abs(hit->y-gate_y)<1200.) || c.on_bridge(p,gate_y))width=d;
                    else if(d>width+400.)break;
                }
                leg.gate_width=std::max(leg.gate_width,width+240.);
            }
        }
    }
    // Place the original arena geometry alongside its trailhead. Use the same
    // faces for native wheel contacts and for the streamed visual mesh.
    const auto materials=extract_world_materials(rom);
    for(unsigned i=0;i<arenas.size();++i){
        auto& arena=arenas[i];
        const auto junction=centers.at(venues[circuit_count+i].key);
        // Blue Lake opens south from its reservoir causeway onto the shore.
        const double inland=i==unsigned(StuntCourse::blue_lake)?1.:-1.;
        // The checkered pad and its arch belong on the spur, clear of passing traffic.
        arena.entry=junction+Point{inland*5500,0};
        arena.center=junction+Point{inland*35500,0};
        const auto table=rom.slice(Rom::lorom_offset(0x03f4a5)+3*(12+i),3);
        const auto scene=extract_scene(rom,Rom::lorom_offset(table[0]|table[1]<<8|table[2]<<16));
        const auto world=extract_world(rom,scene);
        const auto palette=extract_rock_field_palette(rom,static_cast<StuntCourse>(i));
        const auto spawn=std::ranges::find(scene.objects,0x08af0fu,&SceneObject::callback_address);
        const int datum=spawn==scene.objects.end()?0:spawn->position.y;
        for(const auto& inst:world.instances){
            const auto model=std::ranges::find(world.models,inst.visual_descriptor,&WorldModel::descriptor_address);
            if(model==world.models.end() || model->frames.empty())continue;
            for(const auto& poly:model->primitives){
                if(poly.indices.size()<3)continue;
                const auto material=poly.attributes[2];
                const auto shade=unsigned(8+std::abs(int(std::int8_t(poly.attributes[4])))*6/128);
                const auto color=palette[materials.palette_indices[material][shade]];
                const unsigned rgb=((color&31)*255/31<<16)|(((color>>5)&31)*255/31<<8)|((color>>10)&31)*255/31;
                for(unsigned j=2;j<poly.indices.size();++j){
                    ArenaFace face{};face.color=materials.kinds[material] && rgb?rgb:0x808179;
                    unsigned n=0;bool outside=false;
                    for(auto ix:{poly.indices.front(),poly.indices[j-1],poly.indices[j]}){
                        const auto a=world_position(model->frames.front().at(ix),inst);
                        if(std::abs(a[0])>26500 || std::abs(a[2])>26500 || std::abs(a[1]-datum)>11000)outside=true;
                        face.points[n]=arena.center+Point{a[0],a[2]};
                        face.height[n]=land_height(face.points[n])+a[1]-datum-64;++n;
                    }
                    if(outside)continue;
                    const unsigned id=unsigned(arena.faces.size());arena.faces.push_back(face);
                    // Restrict contacts to solid platform/landscape instances.
                    if(inst.opcode!=2)continue;
                    const auto& ps=face.points;
                    const auto [x0,x1]=std::ranges::minmax(ps,{},&Point::x);
                    const auto [z0,z1]=std::ranges::minmax(ps,{},&Point::z);
                    for(int x=bin(x0.x);x<=bin(x1.x);++x)for(int z=bin(z0.z);z<=bin(z1.z);++z)
                        arena_cells_[{x,z}].push_back({i,id});
                }
            }
        }
        // Stop the access road at the near side of the arena. Its native riding
        // surfaces take over inside the field.
        roads.push_back({junction,arena.entry,access_road,580});
        roads.push_back({arena.entry,arena.center-Point{inland*14500,0},access_road,580});
        finish_ribbon(roads,roads.size()-2,false);
    }
    regional_roads([&](std::string_view a,std::string_view b,Road kind,std::initializer_list<Point> via){
        const double width=kind==highway?1050:kind==logging?580:kind==tunnel?740:780;
        std::vector<Point> p;
        for(auto uv:via)p.push_back(from_atlas(uv));
        const auto end=[&](std::string_view key,Point toward){
            const auto it=loops.find(key);
            if(it==loops.end())return centers.at(key);
            auto& c=circuits[it->second];
            // Join a level shoulder facing this regional road. A banked turn or a
            // bridge can be geographically closest and still make a poor entrance.
            Ramp ramp{};
            double best=std::numeric_limits<double>::infinity();
            for(unsigned j=0;j<c.count;++j){
                const auto& s=roads[c.first+j];
                const auto track=s.a,dir=unit(toward-track);
                const auto pub=track+dir*std::min(7200.,distance(toward,track)*.75);
                const auto center=c.pavement(track,c.datum-s.lift_a);
                double height=center?center->y:c.datum-s.lift_a,edge=0.,rise=0.;
                while(edge+100.<distance(pub,track)-2400.){
                    const auto next=c.pavement(track+dir*(edge+100.),height);
                    if(!next)break;
                    rise+=std::abs(next->y-height);height=next->y;edge+=100.;
                }
                const auto tangent=unit(s.b-track);
                double score=distance(track,toward)+rise*95.+
                    6000.*std::abs(dir.x*tangent.x+dir.z*tangent.z);
                if(!center || edge<400.)score+=45000.;
                for(const auto& other:c.ramps)if(distance(track,other.track_end)<4200.)score+=18000.;
                if(score<best){best=score;ramp={pub,track,height,edge};}
            }
            c.ramps.push_back(ramp);
            roads.push_back({ramp.public_end,ramp.track_end,access_road,Ramp::half_width});
            finish_ribbon(roads,roads.size()-1,false);
            return ramp.public_end;
        };
        const auto start=end(a,p.empty()?centers.at(b):p.front());
        const auto finish=end(b,p.empty()?centers.at(a):p.back());
        p.insert(p.begin(),start);p.push_back(finish);
        const auto build=[&](const std::vector<Point>& points,Road type){
            const auto first=roads.size();
            for(unsigned j=1;j<points.size();++j){
                const auto l=points[j-1],r=points[j];
                // Leave space for the intersection before easing into the first bend.
                const auto c1=j>1?l+(r-points[j-2])*.145:l+(r-l)*(loops.contains(a)?.145:.29);
                const auto c2=j+1<points.size()?r-(points[j+1]-l)*.145:r-(r-l)*(loops.contains(b)?.145:.29);
                int steps=std::max(1,int(std::ceil(distance(l,r)/2800.)));
                Point prev=l;
                for(int s=1;s<=steps;++s){
                    const double t=double(s)/steps,u=1-t;
                    const auto next=l*(u*u*u)+c1*(3*u*u*t)+c2*(3*u*t*t)+r*(t*t*t);
                    // Only the narrows and the gorge use civil structures.
                    const auto uv=to_atlas((prev+next)*.5);
                    Road material=type;
                    if(type==viaduct && distance(uv,{1034,557})>15)material=parkway;
                    if(type==tunnel && distance(uv,a=="02"?Point{231,754}:Point{734,229})>13)material=parkway;
                    roads.push_back({prev,next,material,width});prev=next;
                }
            }
            finish_ribbon(roads,first,false);
        };
        if(kind==bridge){
            build({start,p[1],p[2],ferry_course.start,{0,-9500},{0,-4900},{0,river_south}},quay);
            roads.push_back({{0,river_south},{0,river_north},bridge,bridge_width});
            finish_ribbon(roads,roads.size()-1,false);
            build({{0,river_north},{0,10100},{0,15500},p[p.size()-2],finish},quay);
        }else build(p,kind);
    });
}
TrackPose Island::on_circuit(unsigned index,double along,double lateral,bool smooth_heading) const {
    const auto& c=circuits.at(index);
    along=std::fmod(along,c.length);
    if(along<0)along+=c.length;
    auto first=roads.begin()+c.first,end=first+c.count;
    if(index==test_run && along>=first[1].chainage && along<first[2].chainage){
        along=(along-first[1].chainage)*practice_scale_;
        first=practice_line_.begin();end=practice_line_.end();
    }
    const auto& s=*std::prev(std::upper_bound(first,end,along,[](double d,const Segment& seg){return d<seg.chainage;}));
    const auto v=s.b-s.a;
    const double t=(along-s.chainage)/distance(s.a,s.b);
    const auto side=s.side_a+(s.side_b-s.side_a)*t;
    const auto p=s.a+v*t+side*lateral;
    // Adjacent legs share their end normals. Turn the visible car continuously
    // through the join while speed planning still measures the actual bend.
    const auto dir=smooth_heading?Point{side.z,-side.x}:v;
    return {p,deck(p,s,1),std::uint16_t(int(-std::atan2(dir.x,dir.z)*65536./6.28318530718))};
}
std::optional<unsigned> Island::parking_at(Point p) const {
    for(unsigned i=0;i<circuits.size();++i)if(distance(circuits[i].parking(),p)<=640)return i;
    return {};
}
std::vector<unsigned> Island::nearby(Point p,double radius) const {
    std::vector<unsigned> found;
    for(int x=bin(p.x-radius);x<=bin(p.x+radius);++x)
        for(int z=bin(p.z-radius);z<=bin(p.z+radius);++z) {
            const auto it=cells_.find({x,z});
            if(it!=cells_.end())found.insert(found.end(),it->second.begin(),it->second.end());
        }
    std::ranges::sort(found);
    found.erase(std::unique(found.begin(),found.end()),found.end());
    return found;
}
bool Island::water(Point p) const {
    return (p.x>river_west && p.x<river_east && p.z>river_south && p.z<river_north) || ocean(p);
}
bool Island::ocean(Point p) const {
    // The quay includes a short reclaimed embankment on each side of its tidal cut.
    if(venue_at(p,8000))return false;
    if(std::abs(p.x)<22000 && std::abs(p.z-7120)<29000)return false;
    return AtlasSample(p).get(2)<128;
}
namespace {
double road_rise(Point p,Road road){
    if(road!=highway)return 42.;
    // Land the expressway before the Kasumi access junction. Its crossing at
    // the centre keeps the full 2,200 units of overhead clearance.
    const double t=std::max(0.,1.-distance(to_atlas(p),{1318,706})/20.);
    return 42.+2200.*t*t*(3.-2.*t);
}
}
RoadBank road_bank(Point p,Road road){
    if(road==bridge || road==viaduct || road==tunnel || road==circuit_road)return {};
    const double rise=road_rise(p,road);
    if(rise>340.)return {}; // Free space under the flyover.
    const double shoulder=road==logging || road==quarry_cut?75.:125.;
    return {rise,shoulder,shoulder+160.+2.5*rise};
}
double RoadBank::fill(double offset) const {
    if(offset>=reach || !rise)return 0.;
    // Gentle crossfall on the gravel, then a steeper earth bank.
    if(offset<=shoulder)return rise-.05*std::max(0.,offset);
    return (rise-.05*shoulder)*(reach-offset)/(reach-shoulder);
}
double Island::ground(Point p) const {
    if(water(p))return 720.;
    double fill=0.;
    const auto cell=cells_.find({bin(p.x),bin(p.z)});
    if(cell!=cells_.end())for(auto i:cell->second){
        const auto& s=roads[i];
        if(s.venue>=0)continue;
        const auto bank=road_bank(p,s.road);
        const auto v=s.b-s.a,d=p-s.a;
        const auto t=std::clamp((v.x*d.x+v.z*d.z)/squared(v),0.,1.);
        const auto offset=squared(d-v*t);
        const double width=s.half_width(t),reach=width+bank.reach;
        if(offset<reach*reach)fill=std::max(fill,bank.fill(std::sqrt(offset)-width));
    }
    double earth=land_height(p)-fill;
    // Match the native scenery's paved aprons without regrading nearby ramps.
    const auto* c=venue_at(p,52000.);
    if(c)for(auto center:c->forecourts){
        const double reach=std::clamp((5600.-distance(center,p))/3300.,0.,1.);
        earth=std::lerp(earth,std::min(earth,c->grid[0].y+20.),reach*reach*(3.-2.*reach));
    }
    if(!c || c->landscape.samples.empty())return earth;
    const auto local=p-c->origin;
    return c->landscape.surface(local.x,local.z,earth);
}
double Island::road_clearance(Point p) const {
    constexpr double reach=15000;
    double best=reach;
    for(int x=bin(p.x-reach);x<=bin(p.x+reach);++x)for(int z=bin(p.z-reach);z<=bin(p.z+reach);++z){
        const auto it=cells_.find({x,z});
        if(it==cells_.end())continue;
        for(const auto i:it->second){
            const auto& s=roads[i];
            best=std::min(best,std::sqrt(separation(p,s.a,s.b))-s.width);
            if(best<=0)return 0;
        }
    }
    return best;
}
double Island::shore_distance(Point p) const {
    return std::abs(AtlasSample(p).get(2)-128)*atlas_scale;
}
double Island::tunnel_cut(Point p) const {
    const auto uv=to_atlas(p);
    if(!(std::abs(uv.x-231)<22 && std::abs(uv.z-754)<22) &&
       !(std::abs(uv.x-734)<22 && std::abs(uv.z-229)<22))return 0;
    const auto it=tunnel_cells_.find({bin(p.x),bin(p.z)});
    if(it==tunnel_cells_.end())return 0;
    double near=4900.*4900.;
    for(auto i:it->second)near=std::min(near,separation(p,roads[i].a,roads[i].b));
    if(near>=4900.*4900.)return 0;
    double end=1.e7;
    for(const auto& [a,b]:tunnel_portals_)end=std::min({end,distance(p,a),distance(p,b)});
    const auto ease=[](double t){t=std::clamp(t,0.,1.);return t*t*(3-2*t);};
    return 2450.*ease((4900.-std::sqrt(near))/3100.)*ease(end/11500.);
}
double Island::natural_height(Point p) const {
    const AtlasSample s(p);double regional=-4*(s.get(0)+256*s.get(1))+tunnel_cut(p);
    // Cut a level foundation into the hillside and feather it into the driveway.
    for(const auto& house:homes){
        const auto d=p-house.bay();
        if(std::abs(d.x)>4300 || std::abs(d.z)>3700)continue;
        const double edge=std::max({std::abs(d.x-500*house.facing())-1580.,std::abs(d.z)-910.,0.});
        if(edge>1950.)continue;
        const AtlasSample base(house.bay());
        const double t=edge/1950.;
        regional=std::lerp(-4.*(base.get(0)+256*base.get(1)),regional,t*t*(3.-2.*t));
    }
    const auto vent=p-cinder_vent;
    if(std::abs(vent.x)<30000 && std::abs(vent.z)<32000){
        const double r=std::hypot(vent.x/30000.,vent.z/32000.);
        const double angle=std::atan2(vent.z,vent.x);
        const double rim=.19+.022*std::sin(3*angle)+.014*std::cos(5*angle);
        const double cone=std::clamp((1.-r)/(1.-rim),0.,1.);
        regional-=19400*cone*cone-3600*std::max(0.,1.-r/rim);
    }
    if(const auto c=venue_at(p,18000)){
        const double t=std::clamp((c->clearance(p)-4500.)/13500.,0.,1.);
        double earth=std::lerp(c->datum+c->floor,regional,t*t*(3.-2.*t));
        double strength=0.,sum=0.,weighted=0.;
        for(const auto& r:c->ramps){
            const auto v=p-r.track_end,dir=r.outward();
            const double along=v.x*dir.x+v.z*dir.z;
            const double f=std::clamp((18000.-distance(p,r.track_end))/10000.,0.,1.)*
                std::clamp((along+3500.)/3500.,0.,1.);
            if(f<=0.)continue;
            const double weight=f*f*(3.-2.*f);
            weighted+=weight*(r.height+24.);sum+=weight;strength=std::max(strength,weight);
        }
        if(sum>0.){
            double grade=weighted/sum;
            if(auto deck=c->pavement(p,earth))grade=std::max(grade,double(deck->y+24));
            earth=std::lerp(earth,grade,strength);
        }
        return c->verge_height(p,earth);
    }
    return regional;
}
double Island::land_height(Point p) const {
    const double natural=natural_height(p);
    if(road_grades_.empty())return natural;
    const auto cell=cells_.find({bin(p.x),bin(p.z)});
    if(cell==cells_.end())return natural;
    double sum=0.,graded=0.,strength=0.;
    for(auto i:cell->second){
        const auto& road=roads[i];
        if(road.road!=parkway && road.road!=logging && road.road!=highway)continue;
        const auto v=road.b-road.a,d=p-road.a;
        const double t=std::clamp((v.x*d.x+v.z*d.z)/squared(v),0.,1.);
        const auto offset=d-v*t;
        const double reach=road.half_width(t)+2600.;
        if(squared(offset)>=reach*reach)continue;
        const double across=std::hypot(offset.x,offset.z);
        // Hold the road grade through the shoulder before blending back to
        // the hillside. Otherwise the slope can break through the road edge.
        const double f=std::clamp((reach-across)/2200.,0.,1.),weight=f*f*(3.-2.*f);
        const auto& grade=road_grades_[i];
        const double center=std::lerp(grade[0],grade[1],t);
        // Keep a small crossfall on the pavement and feather the cut into the hillside.
        const double bed=center+std::clamp(natural-center,-.035*across,.035*across);
        sum+=weight;graded+=weight*bed;strength=std::max(strength,weight);
    }
    return sum?std::lerp(natural,graded/sum,strength):natural;
}
std::array<double,region_count> Island::biome_weights(Point p) const {
    const AtlasSample s(p);std::array<double,region_count> weights{};
    for(unsigned i=0;i<region_count;++i)weights[i]=s.get(6+i)/255.;
    return weights;
}
bool Island::discover(RoadLog& log,Point p,double y,double lowered) const {
    const auto it=cells_.find({bin(p.x),bin(p.z)});
    if(it==cells_.end())return false;
    bool added=false;
    for(const auto i:it->second){
        const auto& road=roads[i];
        if(!road.discovery_key)continue;
        const auto v=road.b-road.a,d=p-road.a;
        const double t=(d.x*v.x+d.z*v.z)/squared(v);
        if(t<0 || t>1 || squared(d-v*t)>road.half_width(t)*road.half_width(t))continue;
        if(log.contains(road.discovery_key) || (road.road==bridge && gap(p,lowered)))continue;
        if(std::abs(deck(p,road,lowered)-y)<260)added|=log.insert(road.discovery_key).second;
    }
    return added;
}
unsigned Island::road_percent_hundredths(const RoadLog& log) const {
    double total=0,seen=0;
    for(const auto& road:roads)if(road.discovery_key){
        const double length=distance(road.a,road.b);
        total+=length;
        if(log.contains(road.discovery_key))seen+=length;
    }
    return seen?std::max(1u,unsigned(10000.*(seen/total))):0;
}
unsigned Island::map_color(Point p) const {
    const AtlasSample s(p);
    const auto shore=s.get(2)-128.;
    if(shore<0 && ocean(p))return shore<-9?0x223f51:0x30586a;
    const auto elevation=s.get(0)+256.*s.get(1);
    // Muted hypsometric tints leave the route, road hierarchy and symbols legible.
    const double h=std::clamp(elevation/5700.,0.,1.);
    const double dry=s.get(6+ember)/255.,forest=s.get(6+kings_wood)/255.;
    // Light from the north-west reveals ridges independently of elevation.
    const auto height=[](const AtlasSample& a){return a.get(0)+256.*a.get(1);};
    const Point offset{7500,7500};
    const double slope=height(AtlasSample(p+offset))-height(AtlasSample(p-offset));
    const double band=(std::fmod(elevation,450.)<40.?5.:0.)-std::clamp(slope*.042,-25.,32.);
    const auto r=unsigned(61.+44.*h+22.*dry-9.*forest-band);
    const auto g=unsigned(85.+26.*h+5.*forest-band);
    const auto b=unsigned(74.+25.*h-6.*dry-band);
    return r<<16|g<<8|b;
}
std::optional<unsigned> Island::arena_at(Point p) const {
    for(unsigned i=0;i<arenas.size();++i)if(distance(arenas[i].entry,p)<1100)return i;
    return {};
}
bool Island::gap(Point p,double lowered) const {
    return std::abs(p.z-(river_south+leaf_length))<leaf_length*(1.-std::cos(leaf_angle(lowered)));
}
// Grade the recreated grass along the public approaches. The native road and
// landmark meshes retain their exact vertices and placement.
double Island::approach_ground(Point p,double native_y) const {
    const auto* c=venue_at(p,50000);
    if(!c)return native_y;
    const double outside=std::clamp((c->clearance(p)-3500.)/12500.,0.,1.);
    if(outside>0.)native_y=std::lerp(native_y,land_height(p)+80.,outside*outside*(3.-2.*outside));
    double amount=0.;
    for(const auto& r:c->ramps){
        const auto d=p-r.track_end,v=r.outward();
        const double along=d.x*v.x+d.z*v.z;
        if(along<r.edge-300.)continue;
        const double across=std::abs(d.x*v.z-d.z*v.x);
        const double end=std::max(0.,along-distance(r.track_end,r.public_end));
        const double lateral=std::hypot(across,end);
        amount=std::max(amount,std::clamp((8000.-lateral)/4900.,0.,1.));
    }
    if(!amount)return native_y;
    return std::lerp(native_y,std::max(native_y,land_height(p)+80.),amount*amount*(3.-2.*amount));
}
double Island::deck(Point p,Road road,double lowered) const {
    if(road==bridge){
        const double hinge=std::max(0.,std::min(p.z-river_south,river_north-p.z));
        return -28.-hinge*std::tan(leaf_angle(lowered));
    }
    // A continuous foundation carries the road through tidal flats and across the reservoir.
    double base=land_height(p)-road_rise(p,road);
    if(road==viaduct){
        // The deck spans the canyon at bank height, independently of the
        // riverbed. Blend back into the approach before the railings end.
        const double d=distance(to_atlas(p),{1034,557});
        const double t=std::clamp((14.-d)/8.,0.,1.);
        base=std::lerp(base,std::min(base,-4250.),t*t*(3.-2.*t));
    }
    return base;
}
double Island::deck(Point p,const Segment& s,double lowered) const {
    if(s.venue>=0){
        const auto& c=circuits[s.venue];
        const auto d=s.b-s.a,v=p-s.a;
        const double y=c.datum-std::lerp(s.lift_a,s.lift_b,std::clamp((v.x*d.x+v.z*d.z)/squared(d),0.,1.));
        if(auto hit=c.pavement(p,y))return hit->y;
        return y;
    }
    const double base=deck(p,s.road,lowered);
    if(!s.lift_a && !s.lift_b)return base;
    const auto v=s.b-s.a,d=p-s.a;
    return base-std::lerp(s.lift_a,s.lift_b,std::clamp((v.x*d.x+v.z*d.z)/squared(v),0.,1.));
}
WheelSurface Island::surface(Point p,double y,double lowered,bool offroader,const Circuit* venue) const {
    const double terrain=ground(p);
    const auto ramp=[&](Point ring)->std::optional<WheelSurface>{
        const auto d=ring-p;
        if(std::abs(d.x)>jump_width || d.z<jump_gap || d.z>jump_gap+jump_length)return {};
        const double lift=jump_lift*(1.-(d.z-jump_gap)/jump_length);
        if(y>terrain-lift+150.)return {};
        return WheelSurface{int(std::round(terrain-lift)),{0,-31541,-7885},false};
    };
    if(auto hit=ramp(jet_course.finish))return *hit;
    for(const auto& item:pickups)if(item.kind==Find::ring)
        if(auto hit=ramp(item.p))return *hit;
    double height=terrain;
    const Segment* selected=nullptr;
    bool ramp_bank=false;
    double best=std::numeric_limits<double>::max();
    const auto it=cells_.find({bin(p.x),bin(p.z)});
    if(it!=cells_.end())for(const auto i:it->second) {
        const auto& s=roads[i];
        if(s.venue>=0)continue;
        // A ribbon normally has round contact caps. At these two abutments its
        // physical end is square, so the caps cannot span a raised drawbridge.
        if(s.road==quay && p.z>river_south && p.z<river_north && std::abs(p.x)<1000)continue;
        const auto delta=s.b-s.a,offset=p-s.a;
        const double t=std::clamp((offset.x*delta.x+offset.z*delta.z)/squared(delta),0.,1.);
        const auto width=s.half_width(t);
        const double lateral=squared(offset-delta*t);
        if(lateral>width*width){
            if(s.road==access_road){
                const double rim=width+road_bank(p,s.road).reach;
                if(lateral<=rim*rim)ramp_bank=true;
            }
            continue;
        }
        if(s.road==bridge && gap(p,lowered))continue;
        const double h=deck(p,s,lowered);
        if(h<y-300 && terrain-h>340)continue; // Under an elevated deck.
        if(const auto d=std::abs(y-h);d<best){best=d;height=h;selected=&s;}
    }
    if(!selected)for(const auto& j:junctions)if(j.contains(p)){
        selected=&roads[j.arms.front().road];
        height=deck(p,*selected,lowered);best=std::abs(y-height);break;
    }
    if(const auto c=venue?venue:venue_at(p,52000.)){
        if(auto hit=c->pavement(p,y,true)){
            // At a junction the public road owns its shoulder. On separated
            // levels use the surface the wheel is actually approaching.
            const double gap=std::abs(y-hit->y);
            // A car entering beneath a raised panel stays on the lower ground.
            // Allow suspension travel on the deck itself, including hard landings.
            const bool below=!hit->dirt && y>hit->y+60 && terrain-hit->y>140 && std::abs(y-terrain)+24<gap;
            // The raised gravel shoulder also carries wheels above a lower native deck.
            const bool above=!selected && ramp_bank && hit->y>terrain+140 && std::abs(y-terrain)+24<gap;
            if(!below && !above && (!selected || (hit->dirt?gap+120<best:gap<=best+24)))return *hit;
        }
    }
    for(const auto& arena:arenas){
        if(squared(p-arena.entry)>1650.*1650.)continue;
        const double pad=deck(p,access_road,1)-24.;
        if(std::abs(y-pad)<310)return {int(std::lround(pad)),{0,-32512,0},false};
    }
    if(!selected){
        WheelSurface contact{int(std::lround(terrain)),{0,-32512,0},true};
        const auto found=arena_cells_.find({bin(p.x),bin(p.z)});
        if(found!=arena_cells_.end())for(const auto& [arena,index]:found->second){
            const auto& f=arenas[arena].faces[index];
            const auto a=f.points[1]-f.points[0],b=f.points[2]-f.points[0],q=p-f.points[0];
            const double det=a.x*b.z-a.z*b.x;
            if(std::abs(det)<1)continue;
            const double u=(q.x*b.z-q.z*b.x)/det,v=(a.x*q.z-a.z*q.x)/det;
            if(u<0 || v<0 || u+v>1)continue;
            const auto h=f.height[0]+u*(f.height[1]-f.height[0])+v*(f.height[2]-f.height[0]);
            if(h>=contact.y || h<y-300)continue;
            const double dx=((f.height[1]-f.height[0])*b.z-(f.height[2]-f.height[0])*a.z)/det;
            const double dz=(a.x*(f.height[2]-f.height[0])-b.x*(f.height[1]-f.height[0]))/det;
            if(std::abs(dx)>.85 || std::abs(dz)>.85)continue;
            const double k=32512./std::sqrt(1.+dx*dx+dz*dz);
            contact={int(std::lround(h)),{std::int16_t(dx*k),std::int16_t(-k),std::int16_t(dz*k)},false};
        }
        if(!contact.dirt)return contact;
    }
    const auto sample=[&](Point q){return selected?deck(q,*selected,lowered):ground(q);};
    const auto dx=std::clamp((sample(p+Point{8,0})-sample(p-Point{8,0}))/16.,-.7,.7);
    const auto dz=std::clamp((sample(p+Point{0,8})-sample(p-Point{0,8}))/16.,-.7,.7);
    const double k=32512./std::sqrt(1.+dx*dx+dz*dz);
    return {int(std::lround(height)),{std::int16_t(dx*k),std::int16_t(-k),std::int16_t(dz*k)},
        !selected || (!offroader && (selected->road==logging || selected->road==quarry_cut))};
}
unsigned Island::district(Point p) const {
    const auto weights=biome_weights(p);
    return unsigned(std::max_element(weights.begin(),weights.end())-weights.begin());
}
std::optional<Site> Island::nearest_site(Point p,double radius) const {
    std::optional<Site> site;
    for(unsigned i=0;i<sites.size();++i)if(const double d=distance(p,sites[i]);d<=radius){site=Site(i);radius=d;}
    return site;
}
}
