#pragma once
#include "srf/course_surface_material.hpp"
#include <algorithm>
#include <cmath>
#include <map>

namespace srf {
// The two triangles in each cell use the NW to SE diagonal in both the
// enhanced standalone presentation and the island wheel solver.
struct CoastalGrid {
    struct Sample {float x,y,z,shade,sand;};
    static constexpr float step=560;
    float x0{},z0{},sea_level{};
    unsigned cols{},rows{};
    std::vector<Sample> samples;
    float spacing=step;
    double surface(double x,double z,double earth) const {
        const double u=(x-x0)/spacing,v=(z-z0)/spacing;
        if(!cols || u<0 || v<0 || u>=cols-1 || v>=rows-1)return earth;
        const auto i=unsigned(v)*cols+unsigned(u);
        const double dx=u-unsigned(u),dz=v-unsigned(v);
        const double a=samples[i].y,b=samples[i+1].y,c=samples[i+cols].y,d=samples[i+cols+1].y;
        return std::min(earth,a+(dx>=dz?dx*(b-a)+dz*(d-b):dz*(c-a)+dx*(d-c)));
    }
};

inline CoastalGrid coastal_grid(const World& world,const std::map<unsigned,const WorldModel*>& models){
    struct RoadGrade {
        float x0,x1,z0,z1,y0,y1,dx,dz,intercept;
    };
    std::vector<RoadGrade> roads;
    float xmin=1e9f,xmax=-1e9f,zmin=1e9f,zmax=-1e9f,lowest=-1e9f;
    for(const auto& instance:world.instances) {
        auto model=models.find(instance.visual_descriptor);
        if(model==models.end())continue;
        const auto& vertices=model->second->frames.front();
        const bool crest=is_crest(instance.visual_descriptor);
        for(const auto& face:model->second->primitives) {
            const unsigned material=face.attributes[2];
            const bool crest_bank=crest && material>=0x55 && material<=0x59;
            const bool forecourt=instance.visual_descriptor==0xad98 && material==0x01;
            if(face.indices.size()<3 || !(asphalt_material(instance.visual_descriptor,material) || crest_bank || forecourt))continue;
            auto point=[&](unsigned i) {
                auto p=srf::world_position(vertices[face.indices[i]],instance);
                // Both halves include the entire raised embankment. Join the
                // surrounding meadow to its foot, all the way to the outer verge.
                if(crest)p[1]=instance.position.y;
                return p;
            };
            const auto a=point(0);
            for(unsigned i=1;i+1<face.indices.size();++i) {
                const auto b=point(i),c=point(i+1);
                const auto ux=b[0]-a[0],uy=b[1]-a[1],uz=b[2]-a[2];
                const auto vx=c[0]-a[0],vy=c[1]-a[1],vz=c[2]-a[2];
                const auto det=ux*vz-uz*vx;
                if(std::abs(det)<1)continue;
                const auto dx=(uy*vz-uz*vy)/det,dz=(ux*vy-uy*vx)/det;
                const RoadGrade road{float(std::min({a[0],b[0],c[0]})),float(std::max({a[0],b[0],c[0]})),
                    float(std::min({a[2],b[2],c[2]})),float(std::max({a[2],b[2],c[2]})),
                    float(std::min({a[1],b[1],c[1]})),float(std::max({a[1],b[1],c[1]})),
                    float(dx),float(dz),float(a[1]-dx*a[0]-dz*a[2])};
                roads.push_back(road);
                xmin=std::min(xmin,road.x0);xmax=std::max(xmax,road.x1);
                zmin=std::min(zmin,road.z0);zmax=std::max(zmax,road.z1);lowest=std::max(lowest,road.y1);
            }
        }
    }
    if(roads.empty())return {};
    constexpr float step=CoastalGrid::step,margin=13440;
    const float sea_level=lowest+630;
    auto smooth=[](float x){x=std::clamp(x,0.f,1.f);return x*x*(3-2*x);};
    const unsigned cols=unsigned(std::ceil((xmax-xmin+margin*2)/step))+1;
    const unsigned rows=unsigned(std::ceil((zmax-zmin+margin*2)/step))+1;
    CoastalGrid grid{xmin-margin,zmin-margin,sea_level,cols,rows,{}};
    grid.samples.reserve(rows*cols);
    for(unsigned row=0;row<rows;++row)for(unsigned col=0;col<cols;++col) {
        const float x=xmin-margin+col*step,z=zmin-margin+row*step;
        float nearest=1e20f,nearest_y=0,safe_y=-1e9f;
        for(const auto& road:roads) {
            const float px=std::clamp(x,road.x0,road.x1),pz=std::clamp(z,road.z0,road.z1);
            const float distance=(x-px)*(x-px)+(z-pz)*(z-pz);
            const float y=std::clamp(road.dx*px+road.dz*pz+road.intercept,road.y0,road.y1);
            if(distance<nearest) {nearest=distance;nearest_y=y;}
            // Every cell touching pavement must remain below its steepest grade,
            // including cells at the joint between adjacent road pieces.
            if(distance<=2*step*step)
                safe_y=std::max(safe_y,std::min(road.y1,y+step*(std::abs(road.dx)+std::abs(road.dz))));
        }
        const float distance=std::sqrt(nearest);
        const float rolls=.55f*std::sin(x/1590+std::sin(z/2100))+.45f*std::cos(z/1150-x/3600);
        const float shore=smooth((distance+1050*std::sin(x/2900+z/3700)-5500)/5300);
        float y=std::max(nearest_y,safe_y)+18-360*rolls*smooth((distance-800)/1900);
        y=std::lerp(y,sea_level+270,shore);
        grid.samples.push_back({x,y,z,.94f+.11f*rolls,smooth((y-sea_level+320)/230)});
    }
    return grid;
}
}
