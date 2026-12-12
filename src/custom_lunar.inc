// The two outer straights leave room after a boosted landing. The northern
// infield crosses a ridge twice before dropping back to the eastern plain.
constexpr std::array<Point,42> lunar_route{{
    {-16500,-14500},{-16500,-11700},{-16500,-9500},{-16500,-5900},{-16500,-2300},
    {-16500,1300},{-16500,9500},{-16500,20700},{-16500,23900},{-16500,26000},
    {-14500,28100},{-8700,28200},{-3500,17200},{-5700,9800},{-4700,2600},
    {800,-900},{6100,3000},{6800,9700},{4700,16400},{4500,23100},
    {8200,27500},{16100,28900},{20300,26000},{20300,20400},{20300,14500},
    {20300,10400},{20300,6800},{20300,3200},{20300,-2600},{20300,-10400},
    {20300,-17200},{20300,-21800},{17600,-26000},{12500,-28000},{8100,-25900},
    {4400,-22800},{-800,-22800},{-6000,-22800},{-11300,-22800},{-13900,-22100},
    {-15800,-20200},{-16500,-17500}}};
static_assert(lunar_route.size()*samples==lunar_outpost.route_points);

int lunar_crater_offset(int section) {
    constexpr int west=16,east=104;
    return std::abs(section-west)<std::abs(section-east)?section-west:section-east;
}
constexpr std::uint8_t lunar_regolith=26,lunar_bright_rim=27,lunar_basin=28;

int lunar_elevation(int row) {
    // Y increases downwards. Smooth crests alternate with a lower saddle,
    // followed by a level cutting deep enough to drive under intact rock.
    const double ridge=1680*(ease(row,44,51)-ease(row,51,59))+
                       720*(ease(row,57,63)-ease(row,64,70))+
                       2460*(ease(row,66,77)-ease(row,78,90));
    const double cutting=2300*(ease(row,132,141)-ease(row,148,166));
    return int(std::lround(cutting-ridge));
}

// The bowl and its launch berm are part of the same continuous tyre-contact
// mesh. A slow car can drive down the wall and climb the far side.
int lunar_grade(int section,int across) {
    const int offset=lunar_crater_offset(section);
    if(offset < -5 || offset > 6) {
        const double shoulder=std::clamp((3900.-std::abs(across))/2000.,0.,1.);
        return int(std::lround(lunar_elevation(section)*shoulder));
    }
    const double radius=std::hypot(offset*.5,across/3100.);
    double y=0;
    if(radius<1.)y=570.-695.*radius*radius;
    else if(radius<1.36)y=-125.*(1.36-radius)/.36;
    constexpr std::array<int,4> berm{0,98,223,225};
    if(offset>=-5 && offset<=-2) {
        const double shoulder=std::clamp((2700.-std::abs(across))/1200.,0.,1.);
        y-=berm[offset+5]*shoulder;
    }
    // Leave a graded breach in the far rim. An under-speed car can start
    // from the basin floor while the uncut walls still flank the racing line.
    if(offset>=1 && offset<=6) {
        constexpr std::array<int,6> escape{540,440,300,155,55,0};
        const double lane=std::clamp((2900.-std::abs(across))/1200.,0.,1.);
        y=std::lerp(y,double(escape[offset-1]),lane);
    }
    return int(std::lround(y));
}

int lunar_route_grade(int section) {
    // Route points also guide distant opponents and track lap progress while
    // airborne. Follow the flight path across the crater mouth.
    constexpr std::array<int,9> flight{-105,-265,-430,-555,-580,-475,-310,-140,0};
    const int offset=lunar_crater_offset(section);
    return offset>=-4 && offset<=4?flight[offset+4]:lunar_elevation(section);
}

int lunar_landing_width(int offset) {
    return int(std::lround(1000*(ease(offset,0,4)-ease(offset,12,17))));
}
Section lunar_section(const Scene& scene,unsigned i) {
    const int offset=lunar_crater_offset(i);
    const bool crater=offset>=-5 && offset<=4;
    const bool slopes=lunar_elevation(i)!=0;
    const int extra=lunar_landing_width(offset);
    const int toe=(crater?4400:(slopes?3900:2120))+extra, shoulder=(crater?2780:(slopes?1900:1810))+extra;
    const std::array xs{-toe,-shoulder,-1600-extra,-1480-extra,-26,26,1480+extra,1600+extra,shoulder,toe};
    Section row{};
    for(unsigned k=0;k<row.size();++k)row[k]=city_side(scene,i,xs[k],lunar_grade(i,xs[k]));
    return row;
}

// Far-off impact rings cast a lit rim and a dark inner wall across the plain.
void lunar_impact_ring(WorldModel& land,int x,int z,int radius,int height) {
    constexpr std::array<Point,12> rim_points{{{100,0},{90,49},{47,84},{0,94},{-48,85},{-87,50},
        {-100,0},{-86,-47},{-52,-87},{0,-100},{49,-84},{88,-52}}};
    auto vertex=[&](unsigned k,int scale,int rise) -> Vertex {
        return {x+radius*rim_points[k][0]*scale/10000,-rise,z+radius*rim_points[k][1]*scale/10000};
    };
    for(unsigned i=0;i<rim_points.size();++i) {
        const auto j=(i+1)%rim_points.size();
        const int a=height*(10+int(i%3))/10,b=height*(10+int(j%3))/10;
        terrain_quad(land,vertex(i,100,0),vertex(j,100,0),vertex(j,75,b),vertex(i,75,a),lunar_bright_rim);
        terrain_quad(land,vertex(i,75,a),vertex(j,75,b),vertex(j,51,0),vertex(i,51,0),lunar_basin);
    }
}

struct CraterVertex { Vertex p; double radius; };

// Cut the three material contours into each original collision triangle.
// All new vertices lie on its plane, including where the rim interrupts paint.
void lunar_crater_face(WorldModel& road,CraterVertex a,CraterVertex b,CraterVertex c,std::uint8_t outside) {
    auto attributes=face_attributes(a.p,b.p,c.p,0);
    auto emit=[&](const std::vector<CraterVertex>& polygon,std::uint8_t color) {
        attributes[2]=color;
        for(unsigned i=2;i<polygon.size();++i) {
            const auto p=polygon[0].p,q=polygon[i-1].p,r=polygon[i].p;
            if((q.x-p.x)*(r.z-p.z)<=(q.z-p.z)*(r.x-p.x))continue;
            auto& vertices=road.frames.front();
            const auto n=std::uint32_t(vertices.size());
            vertices.insert(vertices.end(),{p,q,r});
            road.primitives.push_back({{n,n+1,n+2},attributes});
        }
    };
    std::vector<CraterVertex> polygon{a,b,c};
    for(const auto [threshold,material]:{std::pair{.61,lunar_basin},{.89,lunar_regolith},{1.10,lunar_bright_rim}}) {
        if(polygon.empty())return;
        std::vector<CraterVertex> inner,outer;
        auto previous=polygon.back();
        for(auto current:polygon) {
            if((previous.radius<threshold)!=(current.radius<threshold)) {
                const double t=(threshold-previous.radius)/(current.radius-previous.radius);
                auto lerp=[&](int p,int q){return int(std::lround(std::lerp(double(p),double(q),t)));};
                const CraterVertex cut{{lerp(previous.p.x,current.p.x),lerp(previous.p.y,current.p.y),
                                        lerp(previous.p.z,current.p.z)},threshold};
                inner.push_back(cut);outer.push_back(cut);
            }
            (current.radius<threshold?inner:outer).push_back(current);
            previous=current;
        }
        emit(inner,material);
        polygon=std::move(outer);
    }
    emit(polygon,outside);
}

#include "lunar_tunnel.inc"

void lunar_world(World& world) {
    const auto scene=lunar_scene();
    world.route_points=scene.points;
    world.instances.clear();
    auto road=model(lunar_road),land=model(lunar_land);
    fill_plain(land,scene,lunar_section,lunar_regolith);
    for(unsigned i=0;i<scene.points.size();++i) {
        const auto a=lunar_section(scene,i),b=lunar_section(scene,(i+1)%scene.points.size());
        const auto offset=lunar_crater_offset(i);
        const bool bowl=offset>=-2 && offset<2;
        for(unsigned k=0;k+1<a.size();++k) {
            if(i==0 && k>=3 && k<=5) {
                if(k==3)finish_asphalt(road,a,b);
                continue;
            }
            std::uint8_t color=lunar_regolith;
            if(k==2 || k==6) {
                color=offset>=-5 && offset < -2 ? (i%2?9:2) : (i%2?15:22);
            } else if(k>=3 && k<=5) {
                color=k==4 && i%2==0?19:0x2a;
            }
            if(offset>=-3 && offset<3) {
                auto sample=[&](Vertex v,unsigned row,int along) {
                    const auto p=scene.points[row].position;
                    return CraterVertex{v,std::hypot(along*.5,std::hypot(v.x-p.x,v.z-p.z)/3100.)};
                };
                const auto l=sample(a[k],i,offset),r=sample(a[k+1],i,offset);
                const auto next_l=sample(b[k],i+1,offset+1),next_r=sample(b[k+1],i+1,offset+1);
                lunar_crater_face(road,l,r,next_r,color);
                lunar_crater_face(road,l,next_r,next_l,color);
            } else quad(road,a[k],a[k+1],b[k+1],b[k],color);
        }
        // Paired amber beacons mark takeoff; pale ones mark the landing lip.
        if(offset==-2 || offset==2 || (!bowl && i%3==0))for(int sign:{-1,1}) {
            const int x=sign*(1720+lunar_landing_width(offset));
            const auto p=city_side(scene,i,x,lunar_grade(i,x));
            const bool beacon=offset==-2 || offset==2;
            const int height=beacon?390:180;
            const auto foot=ring(p.x,p.y,p.z,42,42),top=ring(p.x,p.y-height,p.z,29,29);
            band(land,foot,top,16);
            const auto lens=ring(p.x,p.y-height-65,p.z,35,35);
            const std::uint8_t lamp=offset==-2?9:22;
            band(land,top,lens,lamp);cap(land,lens,lamp);
        }
    }
    for(const auto site:std::array<std::array<int,4>,6>{{{-26800,15000,4200,540},{-22500,26500,2700,450},
        {6000,-8600,3500,630},{28600,-4600,3900,600},{-2500,-8000,2400,500},{-25700,-16000,2700,330}}})
        lunar_impact_ring(land,site[0],site[1],site[2],site[3]);
    add_lunar_tunnel(land,scene);
    add_lunar_scenery(world,land);
    world.models.push_back(std::move(road));world.models.push_back(std::move(land));
    world.instances.push_back({1,lunar_road,0,2,{}});world.instances.push_back({2,lunar_land,0,2,{}});
    world.instances.push_back({3,lunar_start_lights,0,2,lunar_start_lights_origin});
}
