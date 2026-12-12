#include "srf/adventure.hpp"
#include "srf/course_surface_material.hpp"
#include "srf/course_terrain.hpp"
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
bool terrain_face(unsigned course,const WorldInstance& instance,const Polygon& face) {
    if(face.terrain)return true;
    const unsigned d=instance.visual_descriptor,m=face.attributes[2];
    // ROM face normals point up on the exposed side of these ground panels.
    // The same colours occur on tunnel linings, facades and the backs of cliffs.
    if(std::int8_t(face.attributes[4])<=0)return false;
    if(d==0xad60)return m>=0x4c && m<=0x4f;
    if(d==0xd488 || d==0xe2a4)return m>=0x55 && m<=0x57;
    if(instance.opcode!=2 || (course<main_circuit_count && custom_course(CourseId(course))))return false;
    if((m>=0x40 && m<=0x4f) || (m>=0x55 && m<=0x5e))return true;
    if(course==unsigned(CourseId::white_land) && m>=0x5f && m<=0x62)return true;
    if(m>=0x73 && m<=0x76)return d==0xd69c || d==0xd6b8 || d==0xe314 || d==0xfb40;
    if(m>=0x69 && m<=0x6d)return d==0xe5ec || d==0xe608 || d==0xa98c || d==0xa9a8 || d==0xf2d4 || d==0xf2f0;
    if(m==0x89 || m==0x8a)return course!=unsigned(CourseId::big_ravine);
    return course>=main_circuit_count && (m==0x7b || m==0x7c);
}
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
    GridSlot fallback{route.front().position,0};
    // The three trailer layouts encode their starting position as an object.
    // The first AI target can already be in the turn after the start straight.
    if(auto truck=std::ranges::find(scene.objects,0x08af0fu,&SceneObject::callback_address);truck!=scene.objects.end())
        fallback={truck->position,truck->orientation};
    for(unsigned i=0;i<grid.size();++i){
        auto slot=scene.grid[i].value_or(scene.grid[0].value_or(fallback));
        if(!scene.grid[i] && i)slot.position.z-=int(i)*500;
        grid[i]={origin+Point{double(slot.position.x),double(slot.position.z)},datum+slot.position.y,std::uint16_t(slot.orientation<<8)};
    }
    shapes=extract_collision(rom,scene,&walls);
    add_visible_course_walls(walls,rom,scene);
    // Include a full vehicle step on either side of the cell boundary.
    for(unsigned i=0;i<walls.size();++i){
        const auto& w=walls[i];
        for(int x=tile(std::min(w.a.x,w.b.x)-1000);x<=tile(std::max(w.a.x,w.b.x)+1000);++x)
            for(int z=tile(std::min(w.a.z,w.b.z)-1000);z<=tile(std::max(w.a.z,w.b.z)+1000);++z)
                wall_cells[{x,z}].push_back(i);
    }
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
    if(index==unsigned(CourseId::easy_ride))landscape=coastal_grid(world,models);
    if(index==unsigned(CourseId::white_land) || index==unsigned(CourseId::kings_forest)){
        landscape.x0=landscape.z0=-field_extent;
        landscape.spacing=field_step;
        landscape.rows=landscape.cols=2*field_extent/field_step+1;
        for(int z=-field_extent;z<=field_extent;z+=field_step)for(int x=-field_extent;x<=field_extent;x+=field_step)
            landscape.samples.push_back({float(x),8,float(z),0,0});
    }
    const auto add_triangle=[&](Vertex a,Vertex b,Vertex c,bool bank,bool road,bool supports_verge=false){
        const double area=double(b.x-a.x)*(c.z-a.z)-double(b.z-a.z)*(c.x-a.x);
        if(std::abs(area)<1)return;
        const auto id=unsigned(deck_faces.size());
        const auto& face=deck_faces.emplace_back(DeckFace{{a,b,c},bank,road,supports_verge});
        if(road)for(auto v:face.vertices)floor=std::max(floor,v.y+16);
        const auto [l,r]=std::ranges::minmax(face.vertices,{},&Vertex::x);
        const auto [lo,hi]=std::ranges::minmax(face.vertices,{},&Vertex::z);
        for(int x=tile(l.x);x<=tile(r.x);++x)for(int z=tile(lo.z);z<=tile(hi.z);++z)deck_cells[{x,z}].push_back(id);
    };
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
        const auto placed=[&](Vertex local){
            const auto v=world_position(local,instance);
            return Vertex{int(std::lround(v[0])),int(std::lround(v[1])),int(std::lround(v[2]))};
        };
        const auto quad=[&](Vertex a,Vertex b,Vertex c,Vertex d,bool bank){
            a=placed(a);b=placed(b);c=placed(c);d=placed(d);
            add_triangle(a,b,c,bank,!bank);add_triangle(a,c,d,bank,!bank);
        };
        const auto shape=instance.opcode==0x0a?
            std::ranges::find(shapes,instance.command_offset,&CollisionShape::command_offset):shapes.end();
        const bool span=index==unsigned(CourseId::big_ravine) && shape!=shapes.end() && shape->animated_planes;
        const auto& pose=model.frames.at(span?shape->frame:0);
        std::optional<std::pair<Vertex,Vertex>> bounds;
        // Static road panels meet earth. Bridge spans and tunnel interiors have clearance below or overhead.
        const bool at_grade=instance.opcode==2 && model.frames.size()==1 && descriptor!=0xe3d8;
        if(index==unsigned(CourseId::aqua_tunnel) && (descriptor==0xd450 || descriptor==0xd46c))
            for(auto bay:aqua_panel_bays(descriptor))quad(pose.at(bay[0]),pose.at(bay[1]),pose.at(bay[3]),pose.at(bay[2]),false);
        if(index==unsigned(CourseId::lake_side) && descriptor==0xd5a0)
            lake_gravel_quads([&](Vertex a,Vertex b,Vertex c,Vertex d){quad(a,b,c,d,true);});
        if(index==unsigned(CourseId::white_land))
            snowbank_quads(descriptor,pose,[&](Vertex a,Vertex b,Vertex c,Vertex d,unsigned){quad(a,b,c,d,true);});
        for(const auto& face:model.primitives){
            const auto vertex=[&](unsigned j){return placed(pose.at(face.indices[j]));};
            // Static scenery can have vertical facades with no collision
            // command. Keep the actual wall planes, including open doorways.
            if(scenery && model.frames.size()==1 && face.indices.size()==4 && descriptor!=0xa104 && descriptor!=0xa0cc){
                const std::array v{vertex(0),vertex(1),vertex(2),vertex(3)};
                const bool overhead=descriptor==city_land && std::ranges::all_of(v,[](Vertex p){return p.y<-400;});
                const auto upright=[](Vertex a,Vertex b){
                    return std::abs(a.y-b.y)>=100 && std::abs(a.x-b.x)<8 && std::abs(a.z-b.z)<8;
                };
                if(!overhead && ((upright(v[0],v[1]) && upright(v[2],v[3])) || (upright(v[1],v[2]) && upright(v[3],v[0]))))
                    if(auto wall=course_wall_from_face(v))buildings.push_back(*wall);
            }
            if(face.indices.size()<3)continue;
            const bool bank=terrain_face(index,instance,face);
            const bool road=index<main_circuit_count?driving_surface(CourseId(index),instance,face.attributes[2]):
                instance.opcode==2 && std::int8_t(face.attributes[4])>=64;
            if(!bank && !road)continue;
            if(span && road){
                // The wheel solver owns the space between neighbouring planks.
                // Include their range of motion without adding a solid floor.
                const auto frames=std::span(model.frames);
                const auto poses=shape->frame?frames.subspan(shape->frame,1):frames;
                for(const auto& frame:poses)for(auto id:face.indices){
                    const auto v=placed(frame.at(id));
                    if(!bounds)bounds=std::pair{v,v};
                    auto& [lo,hi]=*bounds;
                    lo={std::min(lo.x,v.x),std::min(lo.y,v.y),std::min(lo.z,v.z)};
                    hi={std::max(hi.x,v.x),std::max(hi.y,v.y),std::max(hi.z,v.z)};
                }
            }
            for(unsigned j=2;j<face.indices.size();++j){
                const auto a=vertex(0),b=vertex(j-1),c=vertex(j);
                add_triangle(a,b,c,bank,road,road && !bank && at_grade);
                if(bank && (descriptor==0xad60 || descriptor==0xd488 || descriptor==0xe2a4)){
                    const std::array v{a,b,c};
                    for(unsigned k=0;k<3;++k){
                        const auto u=v[k],w=v[(k+1)%3];
                        if(u.y==instance.position.y && w.y==u.y && u!=w)hill_feet.emplace_back(u,w);
                    }
                }
            }
        }
        if(bounds)bridge_bounds.push_back(*bounds);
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
        // Some tracks have concentric perimeter rails. Keep the public lane
        // open across each rail from the asphalt edge to the outer abutment.
        const double along=mid.x*v.x+mid.z*v.z;
        if(along>ramp.edge-1400. && along<distance(ramp.track_end,ramp.public_end)+800.)return std::pair{lo,hi};
    }
    return {};
}
bool Circuit::on_bridge(Point p,double y) const {
    const auto local=p-origin;
    return std::ranges::any_of(bridge_bounds,[&](const auto& bounds){
        const auto& [lo,hi]=bounds;
        return local.x>=lo.x-80 && local.x<=hi.x+80 && local.z>=lo.z-80 && local.z<=hi.z+80 &&
               y-datum>=lo.y-900 && y-datum<=hi.y+180;
    });
}
std::span<const unsigned> Circuit::nearby_walls(Point world) const {
    const auto p=world-origin;
    const auto it=wall_cells.find({tile(p.x),tile(p.z)});
    if(it==wall_cells.end())return {};
    return it->second;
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
// Blend exposed dry road edges into the island at the elevation of the asphalt.
double Circuit::verge_height(Point p,double earth) const {
    const bool coastal=index==unsigned(CourseId::easy_ride);
    const bool full_fill=coastal || index==unsigned(CourseId::sunset_valley) ||
        index==unsigned(CourseId::night_cruise) || index==unsigned(CourseId::big_ravine) || index==unsigned(CourseId::lake_side);
    const bool low_fill=index==unsigned(CourseId::night_owl) || index==unsigned(CourseId::aqua_tunnel) ||
        index==unsigned(CourseId::sea_breeze) || index==unsigned(CourseId::white_land) ||
        index==unsigned(CourseId::sky_ramp) || index==main_circuit_count;
    if((!full_fill && !low_fill) || clearance(p)>=8500.){
        const double apron=hill_apron(p,earth);
        if(apron<earth)if(auto road=pavement(p,earth))return std::max(apron,double(road->y+24));
        return apron;
    }
    if(coastal)if(auto deck=pavement(p,earth))return std::min(earth,deck->y+24.);
    p=p-origin;
    const double reach=low_fill?1500.:4600.;
    double best=reach*reach,height=earth;
    for(int x=tile(p.x-reach);x<=tile(p.x+reach);++x)
        for(int z=tile(p.z-reach);z<=tile(p.z+reach);++z){
            const auto cell=deck_cells.find({x,z});
            if(cell==deck_cells.end())continue;
            for(auto id:cell->second){
                if(coastal?deck_faces[id].bank:!deck_faces[id].supports_verge)continue;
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
    const auto world=p+origin;
    if(!coastal && std::ranges::any_of(bridge_bounds,[&](const auto& box){
        return p.x>=box.first.x && p.x<=box.second.x && p.z>=box.first.z && p.z<=box.second.z;
    }))return hill_apron(world,earth);
    if(coastal)return hill_apron(world,std::lerp(std::min(height,earth),earth,t*t*(3.-2.*t)));
    // Only build up low shoulders on these raised circuits. Tall spans keep
    // their original clearance, and the verge fades as their approach rises.
    if(low_fill){
        const double gap=std::abs(earth-height);
        const double amount=std::clamp((1250.-gap)/350.,0.,1.)*std::clamp((gap-32.)/32.,0.,1.);
        height=std::lerp(earth,height,amount*amount*(3.-2.*amount));
    }
    double graded=hill_apron(world,std::lerp(height,earth,t*t*(3.-2.*t)));
    // Keep stacked roads and hills exposed where an adjoining higher rim overlaps.
    if(auto surface=pavement(world,earth,true))graded=std::max(graded,double(surface->y+12));
    if(low_fill){
        // The public connector already has a graded turning area. Fade the
        // new shoulder into that approach without tilting its driving surface.
        double fill=1.;
        for(const auto& ramp:ramps){
            const auto v=ramp.outward(),d=world-ramp.track_end;
            const double lateral=std::abs(d.x*v.z-d.z*v.x);
            const double f=std::clamp(std::max((distance(world,ramp.track_end)-4500.)/2000.,
                                               (lateral-2800.)/700.),0.,1.);
            fill=std::min(fill,f);
        }
        graded=std::lerp(earth,graded,fill*fill*(3.-2.*fill));
    }
    return graded;
}
double Circuit::hill_apron(Point p,double earth) const {
    // The hillside meshes end at a raised shelf. Bring the island up to its
    // exposed foot, leaving the course road and access ramps at their own grade.
    p=p-origin;
    double apron=1.,base=earth;
    for(const auto& [a,b]:hill_feet){
        const Point edge{double(b.x-a.x),double(b.z-a.z)},d=p-Point{double(a.x),double(a.z)};
        const auto r=d-edge*std::clamp((d.x*edge.x+d.z*edge.z)/(edge.x*edge.x+edge.z*edge.z),0.,1.);
        const double reach=index==unsigned(CourseId::easy_ride)?3500.:
            std::clamp((earth-datum-a.y)*3.5,3500.,13500.);
        const double fraction=(r.x*r.x+r.z*r.z)/(reach*reach);
        if(fraction<apron){apron=fraction;base=datum+a.y+12.;}
    }
    return std::lerp(std::min(base,earth),earth,apron);
}
std::optional<WheelSurface> Circuit::pavement(Point p,double reference,bool include_banks) const {
    p=p-origin;
    const auto found=deck_cells.find({tile(p.x),tile(p.z)});
    if(found==deck_cells.end())return {};
    std::optional<WheelSurface> best;
    double gap=std::numeric_limits<double>::max();
    for(auto i:found->second){
        const bool bank=deck_faces[i].bank;
        if(!include_banks && !deck_faces[i].road)continue;
        const auto& v=deck_faces[i].vertices;
        const double ax=v[1].x-v[0].x,az=v[1].z-v[0].z,bx=v[2].x-v[0].x,bz=v[2].z-v[0].z;
        const double det=ax*bz-az*bx;
        if(std::abs(det)<1)continue;
        const double x=p.x-v[0].x,z=p.z-v[0].z;
        const double u=(x*bz-z*bx)/det,w=(ax*z-az*x)/det;
        if(u<-.00001 || w<-.00001 || u+w>1.00001)continue;
        const double a=v[1].y-v[0].y,b=v[2].y-v[0].y;
        const double y=datum+v[0].y+u*a+w*b,d=std::abs(reference-y);
        // The road through a tunnel and the slope over it can occupy the same XZ.
        if(best && (d>gap || (d==gap && (bank || !best->dirt))))continue;
        const double dx=(a*bz-b*az)/det,dz=(ax*b-bx*a)/det;
        const double k=32512./std::sqrt(1.+dx*dx+dz*dz);
        if(k<1.)continue; // Vertical at the precision of the wheel solver.
        best=WheelSurface{int(std::lround(y)),{std::int16_t(dx*k),std::int16_t(-k),std::int16_t(dz*k)},bank};gap=d;
    }
    return best;
}
}
