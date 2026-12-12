#pragma once
#include "srf/world.hpp"
#include <algorithm>
#include <cmath>

namespace srf {
inline constexpr int field_extent=49152,field_step=2048;
// The transparent deck is defined by edge lines and opaque cross ribs. Tie
// the glass panel seams to their endpoints, including around the curved bays.
using AquaBay=std::array<unsigned,4>;
inline std::span<const AquaBay> aqua_panel_bays(unsigned descriptor) {
    static constexpr AquaBay straight[]={{2,3,5,4},{11,10,30,31},{36,37,42,43}};
    static constexpr AquaBay curved[]={{7,6,22,13},{22,13,41,15},{44,18,52,24},
                             {52,24,55,25},{57,27,61,29},{61,29,62,30}};
    return descriptor==0xd450?std::span<const AquaBay>(curved):std::span<const AquaBay>(straight);
}

// Gravel tapers into the fixed kerbs at either end of Lake Side's bridge.
template<class Quad>
void lake_gravel_quads(const Quad& quad) {
    for(int side:{-1,1}){
        std::array<Vertex,2> previous;
        for(int z:{-950,-700,-180,320,720,950}){
            const int width=std::abs(z)==950?8:125+int(24*std::sin(z*.009f));
            const std::array row{Vertex{side*960,-10,z},Vertex{side*(960-width),-3,z}};
            if(z!=-950)quad(previous[0],previous[1],row[1],row[0]);
            previous=row;
        }
    }
}

template<class Quad>
void snowbank_strip(const std::vector<Vertex>& pose,std::initializer_list<unsigned> edge,int side,const Quad& quad) {
    constexpr unsigned steps=4;
    const unsigned last=unsigned(edge.size()-1)*steps;
    std::array<Vertex,5> previous;
    for(unsigned i=0;i<=last;++i) {
        const unsigned segment=std::min(i/steps,unsigned(edge.size()-2));
        const float t=float(i-segment*steps)/steps;
        const auto& a=pose.at(edge.begin()[segment]);
        const auto& b=pose.at(edge.begin()[segment+1]);
        // Interpolate the two vertex normals to round off polygon joints.
        auto outward=[&](unsigned k) {
            const auto& p=pose.at(edge.begin()[k?k-1:k]);
            const auto& q=pose.at(edge.begin()[std::min(k+1,unsigned(edge.size()-1))]);
            const float length=std::hypot(float(q.z-p.z),float(q.x-p.x));
            return std::array{side*(q.z-p.z)/length,side*(p.x-q.x)/length};
        };
        const auto n=outward(segment),m=outward(segment+1);
        const float dx=std::lerp(n[0],m[0],t),dz=std::lerp(n[1],m[1],t);
        const float x=std::lerp(float(a.x),float(b.x),t),z=std::lerp(float(a.z),float(b.z),t);
        const float taper=std::min({1.f,i/4.f,(last-i)/4.f});
        const float drift=.5f+.5f*std::sin(x*.0017f+z*.0011f);
        const float width=285+210*drift,height=taper*(68+45*drift);
        constexpr float across[]{0,.32f,.62f,.77f,1},rise[]{0,.53f,1,.88f,0};
        std::array<Vertex,5> row;
        for(unsigned k=0;k<row.size();++k) {
            const float offset=96+width*across[k];
            row[k]=Vertex{int(x+dx*offset),int(std::lerp(float(a.y),float(b.y),t)+14-height*rise[k]),int(z+dz*offset)};
        }
        if(i)for(unsigned k=1;k<row.size();++k)
            quad(previous[k-1],previous[k],row[k],row[k-1],k);
        previous=row;
    }
}
template<class Quad>
void snowbank_quads(unsigned descriptor,const std::vector<Vertex>& pose,const Quad& quad) {
    auto bank=[&](std::initializer_list<unsigned> edge,int side){snowbank_strip(pose,edge,side,quad);};
    if(descriptor==0xbe8c){bank({2,5,8},1);bank({7,10,14},-1);}
    if(descriptor==0xf92c){bank({2,23,26},1);bank({19,22,42},-1);}
    if(descriptor==0xef00)bank({3,9,19,24,26,27},-1);
}
}
