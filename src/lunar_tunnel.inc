// Profiles run from the driver's left to right. The crown of the excavation
// stays well below the surrounding plain (world Y=0).
constexpr std::array<Point,8> tunnel_arch{{{-1870,0},{-1870,830},{-1480,1360},{-760,1590},
    {760,1590},{1480,1360},{1870,830},{1870,0}}};

Vertex tunnel_lamp(const Scene& scene,unsigned i,int side) {
    return city_side(scene,i,side*1250,scene.points[i].position.y-1360);
}
std::vector<Vertex> tunnel_lamps(const Scene& scene) {
    std::vector<Vertex> lamps;
    for(unsigned i=lunar_tunnel_entry;i<=lunar_tunnel_exit;++i)
        for(int side:{-1,1})lamps.push_back(tunnel_lamp(scene,i,side));
    return lamps;
}

void add_lunar_tunnel_walls(std::vector<CourseWall>& walls,const Scene& scene) {
    for(unsigned i=lunar_tunnel_entry;i<lunar_tunnel_exit;++i)for(int sign:{-1,1}) {
        const int across=sign*(tunnel_arch.back()[0]-60);
        const auto a=city_side(scene,i,across,scene.points[i].position.y);
        const auto b=city_side(scene,i+1,across,scene.points[i+1].position.y);
        walls.push_back({a,b,a.y-tunnel_arch[1][1],b.y-tunnel_arch[1][1]});
    }
}

void add_lunar_tunnel(WorldModel& land,const Scene& scene) {
    using Arch=std::array<Vertex,tunnel_arch.size()>;
    const auto arch=[&](unsigned row,bool rib) {
        Arch vertices;
        for(unsigned k=0;k<vertices.size();++k) {
            const auto [across,clearance]=tunnel_arch[k];
            const int width=rib?across-(across>0?60:-60):across;
            const int height=rib && clearance?clearance-65:clearance;
            vertices[k]=city_side(scene,row,width,scene.points[row].position.y-height);
        }
        return vertices;
    };
    const auto ridge=[&](unsigned row) {
        // The skirt meets the upper lips of the road cutting on both sides.
        constexpr std::array<Point,8> profile{{{-3900,0},{-3110,-290},{-2340,-580},{-950,-960},
            {830,-790},{2200,-550},{3140,-245},{3900,0}}};
        Arch vertices;
        for(unsigned k=0;k<vertices.size();++k) {
            const auto [x,y]=profile[k];
            const int variation=y?int((row*47+k*29)%145):0;
            vertices[k]=city_side(scene,row,x,y-variation);
        }
        return vertices;
    };
    for(unsigned i=lunar_tunnel_entry;i<lunar_tunnel_exit;++i) {
        const auto a=arch(i,false),b=arch(i+1,false);
        const auto beam=arch(i,true),next_beam=arch(i+1,true);
        const auto overburden=ridge(i),next_overburden=ridge(i+1);
        for(unsigned k=0;k+1<a.size();++k) {
            const auto j=k+1;
            const auto end_rib=between(beam[k],next_beam[k],1,14);
            const auto end_rib_j=between(beam[j],next_beam[j],1,14);
            const auto end_lining=between(a[k],b[k],1,14);
            const auto end_lining_j=between(a[j],b[j],1,14);
            // The inset ribs have a front and a rear flange. Roof and wall
            // panels face inward so they stay visible from the cockpit.
            quad(land,a[k],beam[k],beam[j],a[j],22);
            quad(land,beam[k],end_rib,end_rib_j,beam[j],15);
            quad(land,end_rib,end_lining,end_lining_j,end_rib_j,14);
            quad(land,end_lining,b[k],b[j],end_lining_j,(k==0 || k==6)?14:16);
            terrain_quad(land,overburden[k],overburden[j],next_overburden[j],next_overburden[k],
                 k==2 || k==5?lunar_bright_rim:lunar_regolith);
            // Portal faces fill the rock around the bore, leaving the entire
            // driving opening clear, even when seen from the adjoining cut.
            if(i==lunar_tunnel_entry)
                quad(land,a[k],a[j],overburden[j],overburden[k],lunar_basin);
            if(i+1==lunar_tunnel_exit)
                quad(land,b[j],b[k],next_overburden[k],next_overburden[j],lunar_basin);
        }
    }
    for(unsigned i=lunar_tunnel_entry;i<=lunar_tunnel_exit;++i)for(int side:{-1,1}) {
        const auto p=tunnel_lamp(scene,i,side);
        // Westbound bore: the fixtures run lengthwise along the ceiling.
        block(land,p.x,p.z,p.y-25,p.y-122,165,62,14);
        const auto lens=ring(p.x,p.y,p.z,137,38);
        band(land,lens,ring(p.x,p.y-25,p.z,150,47),25);
        quad(land,lens[3],lens[2],lens[1],lens[0],25);
    }
}
