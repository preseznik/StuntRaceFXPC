#include "srf/adventure.hpp"
#include <algorithm>
#include <cmath>
#include <fstream>
#include <iostream>
#include <map>
#include <limits>
#include <numbers>

namespace {
using namespace srf;
using namespace srf::adventure;

double dot(Point a, Point b) { return a.x*b.x+a.z*b.z; }
double cross(Point a, Point b) { return a.x*b.z-a.z*b.x; }

struct Edge { Vertex a,b,inside; unsigned uses{}; };
using Key = std::array<int,3>;
std::map<std::pair<Key,Key>,Edge> road_edges(const Circuit& course) {
    std::map<std::pair<Key,Key>,Edge> edges;
    for (const auto& face : course.deck_faces) {
        if (!face.road || face.bank) continue;
        for (int i=0;i<3;++i) {
            const auto a=face.vertices[i], b=face.vertices[(i+1)%3];
            const Key first{a.x,a.y,a.z}, second{b.x,b.y,b.z};
            auto& e=edges[std::minmax(first,second)];
            if (!e.uses) e={a,b,face.vertices[(i+2)%3],0};
            ++e.uses;
        }
    }
    return edges;
}

bool wall_on_path(const Circuit& course,Point edge,Point outward,double y) {
    const auto intersects=[&](const CourseWall& w) {
        const Point start{double(w.a.x),double(w.a.z)}, delta{double(w.b.x-w.a.x),double(w.b.z-w.a.z)};
        const auto offset=start-(edge-course.origin);
        // Clip the finite wall against the swept width of the Coupe. On narrow
        // banks the front corner reaches the wall before its centre line does.
        double lo=0.,hi=1.;
        const auto clip=[&](double v,double change,double from,double to){
            if(std::abs(change)<.001)return v>=from && v<=to;
            double a=(from-v)/change,b=(to-v)/change;
            if(a>b)std::swap(a,b);
            lo=std::max(lo,a);hi=std::min(hi,b);return lo<=hi;
        };
        if(!clip(dot(offset,outward),dot(delta,outward),-450.,520.) ||
           !clip(cross(offset,outward),cross(delta,outward),-180.,180.))return false;
        const double t=(lo+hi)*.5;
        return y-course.datum-130<=std::lerp(w.a.y,w.b.y,t) && y-course.datum+25>=std::lerp(w.top_a,w.top_b,t);
    };
    return std::ranges::any_of(course.walls,intersects) || std::ranges::any_of(course.buildings,intersects);
}

struct Crossing { const char* result; int out{},back{},depth{}; bool reached_bank{}; };

bool wheels_on(const Drive& car,bool dirt) {
    unsigned supported=0;
    for(const auto& wheel:car.vehicle().wheels){
        const auto x=std::int16_t(wheel.word(0x1e)), y=std::int16_t(wheel.word(0x20)), z=std::int16_t(wheel.word(0x22));
        const auto surface=car.at(x,y,z);
        const int clearance=surface.y-y;
        if(surface.dirt==dirt && clearance>=-32 && clearance<=120)++supported;
    }
    return supported>=2;
}
Crossing drive_edge(Drive& car,Session& session,const Circuit& c,Point edge,Point normal,double y,
                    bool event,double slant,double runup,int bank_target) {
    const auto& island=session.island;
    const auto* venue=event?&c:nullptr;
    const Point tangent{-normal.z,normal.x};
    const auto direction=normal+tangent*slant;
    const auto start=edge-direction*(runup>0.?runup:slant==0.?420.:285.);
    const auto pavement=island.surface(start,y-60,car.bridge_position(),false,venue);
    if (pavement.dirt || std::abs(y-pavement.y)>420) return {"no approach"};
    const auto yaw=std::uint16_t(std::lround(-std::atan2(direction.x,direction.z)*65536/(2*std::numbers::pi)));
    car.spawn(start,yaw,pavement.y);
    bool outside=false;
    Crossing r{"outward incomplete"};
    for (int tick=0;tick<150;++tick) {
        const auto previous=car.position();
        const int speed=std::int16_t(car.vehicle().body.word(0x4a));
        const bool turn_back=outside && slant!=0.;
        std::optional<std::int16_t> steering;
        if(turn_back){
            const auto goal=edge+tangent*std::copysign(1450.,slant)-normal*550.-previous;
            const auto yaw=car.vehicle().body.word(0x24)*2.*std::numbers::pi/65536.;
            const auto angle=std::remainder(std::atan2(goal.x,goal.z)+yaw,2.*std::numbers::pi);
            steering=std::int16_t(std::clamp(angle*95000.,-32767.,32767.));
        }
        const int controls=outside && !turn_back?0x40:speed>(turn_back?55:runup>500.?150:75)?0:0x10;
        car.step(controls,steering,venue);
        if (car.rescue() || car.recovered) { r.result="recovery"; break; }
        const auto p=car.position();
        if (event) {
            session.advance_race(car,previous);
            if (distance(p,car.position())>1.) { r.result="event barrier"; break; }
        }
        const int body_y=std::int16_t(car.vehicle().body.word(0x20));
        const auto surface=island.surface(p,body_y,car.bridge_position(),false,venue);
        const int offset=int(dot(p-edge,normal)), gap=surface.y-body_y;
        // A landing on another road, or under a different deck, cannot verify this join.
        if (std::abs(dot(p-edge,tangent))>1800 || offset>1800 || (outside && offset < -700)) {
            r.result="left sample";break;
        }
        r.depth=std::max(r.depth,-gap);
        if (!outside) r.out=std::max(r.out,offset);
        const bool grounded=gap>=-30 && gap<=155;
        if (!outside && offset>=bank_target && surface.dirt && grounded && wheels_on(car,true)) {outside=true;r.reached_bank=true;r.result="return incomplete";}
        if (outside && offset<=-150 && !surface.dirt && std::abs(surface.y-y)<600 && grounded && wheels_on(car,false)) {
            r.back=-offset;r.result=r.depth>60?"penetration":"round trip";break;
        }
    }
    return r;
}

struct Location {unsigned segment; double chainage; const char* side;};
Location location(const Island& island,const Circuit& c,Point p,double y,Point outward) {
    double best=std::numeric_limits<double>::max();
    Location result{};
    for (unsigned j=0;j<c.count;++j) {
        const auto& road=island.roads[c.first+j];
        const auto d=road.b-road.a;
        const double t=std::clamp(dot(p-road.a,d)/dot(d,d),0.,1.);
        const auto offset=p-(road.a+d*t);
        const double dy=y-(c.datum-std::lerp(road.lift_a,road.lift_b,t));
        const double score=dot(offset,offset)+dy*dy;
        if (score>=best) continue;
        best=score;
        result={j,road.chainage+t*distance(road.a,road.b),cross(d,outward)>0?"left":"right"};
    }
    return result;
}

void survey(const Rom& rom,const Island& island,const Circuit& course,std::ostream& out) {
    Session session{island,{},std::nullopt,0,0,{}};
    session.profile.xp=4000;
    Drive car(rom,island,session.profile);
    car.spawn(course.parking(),0);
    if (!session.enter_circuit(course.index,car)) throw std::runtime_error("Unable to start circuit event");
    while (session.countdown()) session.advance_race(car,car.position());
    const auto initial=session.race;
    for (const auto& [key,e]:road_edges(course)) {
        if (e.uses!=1) continue;
        const Point a{double(e.a.x),double(e.a.z)}, b{double(e.b.x),double(e.b.z)};
        const double len=distance(a,b);
        if (len<1.) continue;
        const auto along=(b-a)*(1./len);
        Point normal{along.z,-along.x};
        if (dot(Point{double(e.inside.x),double(e.inside.z)}-a,normal)>0) normal=normal*-1.;
        // Probe both ends of each rim segment as well as long straights.
        const int steps=std::max(1,int(std::ceil(len/1200.)));
        for (int k=0;k<=steps;++k) {
            const double t=std::clamp(k/double(steps),std::min(.25,65./len),1.-std::min(.25,65./len));
            const auto local=a+(b-a)*t, edge=course.origin+local;
            const double y=course.datum+std::lerp(e.a.y,e.b.y,t);
            const auto next=course.pavement(edge+normal*45.,y,true);
            if (next && !next->dirt && std::abs(next->y-y)<65) continue; // split triangle on the same road
            const auto outer=island.surface(edge+normal*85.,y-60,1,false,&course);
            const int step=outer.y-int(y);
            const auto soil=course.pavement(edge+normal*150.,y-60,true);
            const bool imported_bank=soil && soil->dirt && std::abs(soil->y-y)<460;
            const bool span=course.on_bridge(edge,y);
            const bool wall=wall_on_path(course,edge,normal,y);
            const auto where=location(island,course,edge,y,normal);
            for (const bool event:{false,true}) {
                const int target=wall && imported_bank?85:150;
                Crossing result{"no approach"};
                std::string attempts;
                int worst_depth=0;
                constexpr std::array<std::pair<double,double>,5> approaches{{{0.,420.},{1.4,285.},{-1.4,285.},{0.,1050.},{.65,180.}}};
                for (const auto& [slant,runup] : approaches) {
                    if (event) session.race=initial;
                    auto attempt=drive_edge(car,session,course,edge,normal,y,event,slant,runup,target);
                    if (!attempts.empty()) attempts+='|';
                    attempts+=attempt.result;
                    worst_depth=std::max(worst_depth,attempt.depth);
                    if (attempt.back || (attempt.reached_bank && !result.reached_bank) ||
                        (attempt.reached_bank==result.reached_bank && attempt.out>=result.out)) result=attempt;
                    if (attempt.back || (wall && !imported_bank) || std::abs(step)>330) break;
                }
                out<<course.index<<','<<event<<','<<int(local.x)<<','<<int(local.z)<<','<<int(y-course.datum)
                   <<','<<normal.x<<','<<normal.z<<','<<where.segment<<','<<int(where.chainage)<<','<<where.side<<','<<step<<','<<imported_bank<<','<<span<<','<<wall<<','<<result.result
                   <<','<<result.out<<','<<result.back<<','<<target<<','<<result.depth<<','<<worst_depth<<','<<result.reached_bank<<','<<attempts<<'\n';
            }
        }
    }
    out.flush();
}
}

int main(int argc,char** argv) try {
    if (argc<3) {std::cerr<<"Usage: adventure_bank_survey ROM results.csv [course index]\n";return 2;}
    const auto rom=Rom::load(argv[1]);
    const Island island(rom);
    std::ofstream out(argv[2]);
    out.exceptions(std::ios::failbit|std::ios::badbit);
    out<<"course,event,x,z,y,outward_x,outward_z,segment,chainage,side,step,native_bank,bridge,wall,result,out,back,bank_target,depth,worst_depth,reached_bank,attempts\n";
    for (const auto& c:island.circuits)
        if (argc==3 || c.index==unsigned(std::stoi(argv[3]))) survey(rom,island,c,out);
    return 0;
} catch(const std::exception& e) {std::cerr<<e.what()<<'\n';return 1;}
