#include "srf/adventure.hpp"
#include "srf/course_surface_material.hpp"
#include <algorithm>
#include <cmath>
#include <limits>

namespace srf::adventure {
World circuit_world(const Rom& rom,unsigned id) {
    if(id<main_circuit_count && custom_course(CourseId(id))){
        auto world=extract_world(rom);
        add_custom_models(world,CourseId(id));
        return world;
    }
    return extract_world(rom,circuit_scene(rom,id));
}
namespace {
int tile(double coordinate){return int(std::floor(coordinate/2048.));}
}
void Circuit::import(const Rom& rom,const Scene& scene,Point center,double base){
    const auto world=circuit_world(rom,index);
    const auto& route=scene.points;
    const auto [west,east]=std::ranges::minmax_element(route,{},[](const auto& p){return p.position.x;});
    const auto [south,north]=std::ranges::minmax_element(route,{},[](const auto& p){return p.position.z;});
    origin={std::round(center.x-(west->position.x+east->position.x)*.5),
            std::round(center.z-(south->position.z+north->position.z)*.5)};
    minimum=origin+Point{double(west->position.x),double(south->position.z)};
    maximum=origin+Point{double(east->position.x),double(north->position.z)};
    datum=std::round(base);
    for(unsigned i=0;i<grid.size();++i){
        // Battle, Bonus and Practice may provide fewer original grid slots.
        auto slot=scene.grid[i].value_or(scene.grid[0].value_or(GridSlot{route.front().position,0}));
        if(!scene.grid[i] && i)slot.position.z-=int(i)*500;
        grid[i]={origin+Point{double(slot.position.x),double(slot.position.z)},datum+slot.position.y,std::uint16_t(slot.orientation<<8)};
    }
    shapes=extract_collision(rom,scene,&walls);
    add_visible_course_walls(walls,rom,scene);
    // Match CourseScenery's paired trunk/crown and Night Cruise's smaller trees.
    for(const auto& o:scene.objects){
        const bool forest=index==unsigned(CourseId::kings_forest) &&
            (o.callback_address==0x098b3b || o.callback_address==0x09e0ff);
        const bool coastal=index==unsigned(CourseId::easy_ride) && o.template_word==0xa104;
        if(!forest && !coastal && !(index==unsigned(CourseId::night_cruise) && o.callback_address==0x098bd4))continue;
        const auto p=origin+Point{double(o.position.x),double(o.position.z)};
        const double h=coastal || o.callback_address==0x098b3b?2100.:forest?1050.:760.;
        trees.push_back({{p,datum+o.position.y,h*.043,h},o.command_offset});
    }
    std::map<unsigned,const WorldModel*> models;
    for(const auto& model:world.models)models.emplace(model.descriptor_address,&model);
    for(const auto& instance:world.instances){
        const auto it=models.find(instance.visual_descriptor);
        if(it==models.end() || it->second->frames.empty())continue;
        const auto& model=*it->second;
        const auto descriptor=instance.visual_descriptor;
        // The two stands, cottages and fuel station stand on the grid's level.
        // The island's fallback earth can be far below the native forecourt.
        if((descriptor==0xab68 || descriptor==0xab84 || descriptor==0xac2c || descriptor==0xac48 || descriptor==0xad98) &&
           datum+instance.position.y==grid[0].y)
            forecourts.push_back(origin+Point{double(instance.position.x),double(instance.position.z)});
        const bool scenery=instance.opcode==0x0c || descriptor==city_land || descriptor==mesa_land || descriptor==lunar_land;
        for(const auto& face:model.primitives){
            const auto vertex=[&](unsigned j){
                const auto p=world_position(model.frames.front().at(face.indices[j]),instance);
                return Vertex{int(std::lround(p[0])),int(std::lround(p[1])),int(std::lround(p[2]))};
            };
            // Static scenery can have vertical facades with no collision
            // command. Keep the actual wall planes, including open doorways.
            if(scenery && model.frames.size()==1 && face.indices.size()==4 && descriptor!=0xa104 && descriptor!=0xa0cc){
                const std::array v{vertex(0),vertex(1),vertex(2),vertex(3)};
                if(descriptor==city_land && std::ranges::all_of(v,[](Vertex p){return p.y<-400;}))continue;
                const auto upright=[](Vertex a,Vertex b){
                    return std::abs(a.y-b.y)>=100 && std::abs(a.x-b.x)<8 && std::abs(a.z-b.z)<8;
                };
                if((upright(v[0],v[1]) && upright(v[2],v[3])) || (upright(v[1],v[2]) && upright(v[3],v[0])))
                    if(auto wall=course_wall_from_face(v))buildings.push_back(*wall);
            }
            if(face.indices.size()<3)continue;
            // These are the grass panels between Easy Ride's asphalt and its
            // retaining walls. The same material range also covers steep back faces.
            const bool bank=index==unsigned(CourseId::easy_ride) && instance.opcode==2 &&
                face.attributes[2]>=0x55 && face.attributes[2]<=0x59;
            if(index<main_circuit_count){
                if(!bank && !driving_surface(CourseId(index),instance,face.attributes[2]))continue;
            }else if(instance.opcode!=2 || std::int8_t(face.attributes[4])<64)continue;
            for(unsigned j=2;j<face.indices.size();++j){
                DeckFace f{{vertex(0),vertex(j-1),vertex(j)},bank};
                if(bank){
                    const auto& [a,b,c]=f.vertices;
                    const double x=b.x-a.x,z=b.z-a.z,y=b.y-a.y,u=c.x-a.x,v=c.z-a.z,w=c.y-a.y;
                    if(std::hypot(y*v-z*w,x*w-y*u)>.8*std::abs(x*v-z*u))continue;
                }
                if(!bank)for(const auto& v:f.vertices)floor=std::max(floor,v.y+16);
                const unsigned id=unsigned(deck_faces.size());deck_faces.push_back(f);
                const auto [l,r]=std::ranges::minmax(f.vertices,{},&Vertex::x);
                const auto [b,t]=std::ranges::minmax(f.vertices,{},&Vertex::z);
                for(int x=tile(l.x);x<=tile(r.x);++x)for(int z=tile(b.z);z<=tile(t.z);++z)deck_cells[{x,z}].push_back(id);
            }
        }
    }
}
// Clip only the part of a rail across the public road. Input endpoints are
// course-local. The same interval cuts the painted panels and their contacts.
std::optional<std::pair<double,double>> Circuit::wall_opening(Point a,Point b) const {
    for(const auto& ramp:ramps){
        const auto v=ramp.outward(),q=a+origin-ramp.track_end,d=b-a;
        const double start=q.x*v.z-q.z*v.x,span=d.x*v.z-d.z*v.x;
        if(std::abs(span)<1.)continue;
        double lo=(-720.-start)/span,hi=(720.-start)/span;
        if(lo>hi)std::swap(lo,hi);
        lo=std::max(0.,lo);hi=std::min(1.,hi);
        if(hi<=lo)continue;
        const auto mid=q+d*((lo+hi)*.5);
        if(std::abs(mid.x*v.x+mid.z*v.z-ramp.edge)<1400.)return std::pair{lo,hi};
    }
    return {};
}
double Circuit::clearance(Point p) const {
    return std::max({0.,minimum.x-p.x,p.x-maximum.x,minimum.z-p.z,p.z-maximum.z});
}
const Circuit* Island::venue_at(Point p,double margin) const {
    const Circuit* found=nullptr;
    for(const auto& c:circuits){
        if(!c.count)continue;
        const double d=c.clearance(p);
        if(d<=margin){found=&c;margin=d;}
    }
    return found;
}
// Easy Ride's elevated bends are edged by grass. The common island floor can be
// several car heights below them. Grade from the nearest actual edge, including
// camber, so a wheel straddling the road can come back from either side.
double Circuit::verge_height(Point p,double earth) const {
    if(auto deck=pavement(p,earth))return std::min(earth,deck->y+24.);
    p=p-origin;
    constexpr double reach=4600.;
    double best=reach*reach,height=earth;
    for(int x=tile(p.x-reach);x<=tile(p.x+reach);++x)
        for(int z=tile(p.z-reach);z<=tile(p.z+reach);++z){
            const auto cell=deck_cells.find({x,z});
            if(cell==deck_cells.end())continue;
            for(auto id:cell->second){
                if(deck_faces[id].bank)continue;
                const auto& v=deck_faces[id].vertices;
                for(int i=0;i<3;++i){
                    const auto& a=v[i];const auto& b=v[(i+1)%3];
                    const double dx=b.x-a.x,dz=b.z-a.z,len2=dx*dx+dz*dz;
                    if(len2<1.)continue;
                    const double t=std::clamp(((p.x-a.x)*dx+(p.z-a.z)*dz)/len2,0.,1.);
                    const double u=p.x-a.x-dx*t,w=p.z-a.z-dz*t;
                    if(u*u+w*w>=best)continue;
                    best=u*u+w*w;height=datum+std::lerp(double(a.y),double(b.y),t)+24.;
                }
            }
        }
    const double t=std::sqrt(best)/reach;
    return std::lerp(std::min(height,earth),earth,t*t*(3.-2.*t));
}
std::optional<WheelSurface> Circuit::pavement(Point p,double reference,bool include_banks) const {
    p=p-origin;
    const auto found=deck_cells.find({tile(p.x),tile(p.z)});
    if(found==deck_cells.end())return {};
    std::optional<WheelSurface> best;
    double gap=std::numeric_limits<double>::max();
    for(auto i:found->second){
        const bool bank=deck_faces[i].bank;
        if(bank && (!include_banks || (best && !best->dirt)))continue;
        const auto& v=deck_faces[i].vertices;
        const double ax=v[1].x-v[0].x,az=v[1].z-v[0].z,bx=v[2].x-v[0].x,bz=v[2].z-v[0].z;
        const double det=ax*bz-az*bx;
        if(std::abs(det)<1)continue;
        const double x=p.x-v[0].x,z=p.z-v[0].z;
        const double u=(x*bz-z*bx)/det,w=(ax*z-az*x)/det;
        if(u<-.00001 || w<-.00001 || u+w>1.00001)continue;
        const double a=v[1].y-v[0].y,b=v[2].y-v[0].y;
        const double y=datum+v[0].y+u*a+w*b,d=std::abs(reference-y);
        if(d>=gap && (!best || !best->dirt || bank))continue;
        const double dx=(a*bz-b*az)/det,dz=(ax*b-bx*a)/det;
        const double k=32512./std::sqrt(1.+dx*dx+dz*dz);
        best=WheelSurface{int(std::lround(y)),{std::int16_t(dx*k),std::int16_t(-k),std::int16_t(dz*k)},bank};gap=d;
    }
    return best;
}
}
