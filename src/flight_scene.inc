namespace {
namespace flight_art {
using srf::flight::Course;
using srf::flight::Vec;
using srf::flight::cross;
using srf::flight::unit;
constexpr float scale=1.f/3000;
constexpr float tau=2*std::numbers::pi_v<float>;

struct Color { float r,g,b; };
constexpr Color rgb(unsigned h) { return {float((h>>16)&255)/255,float((h>>8)&255)/255,float(h&255)/255}; }
constexpr Color tint(Color c,float k) { return {c.r*k,c.g*k,c.b*k}; }
using Mesh=std::vector<GpuVertex>;
// Dedicated flight materials share the N64 texture filter and Remastered lighting.
enum class Material { flat=0, grass=-61, rock=-62, sand=-63, water=-64, metal=-65 };

void triangle(Mesh& out,Vec a,Vec b,Vec c,Color color,Material material=Material::flat,
              SurfaceFinish finish=SurfaceFinish::none) {
    const auto normal=cross(b-a,c-a);
    const bool horizontal=std::abs(normal.y)>=std::max(std::abs(normal.x),std::abs(normal.z));
    for(auto p:{a,b,c}) {
        GpuVertex vertex{p.x*scale,p.y*scale,p.z*scale,color.r,color.g,color.b};
        vertex.u=horizontal || std::abs(normal.z)>std::abs(normal.x)?p.x:p.z;
        vertex.v=horizontal?p.z:p.y;
        vertex.texture=float(material);
        vertex.finish=finish;
        out.push_back(vertex);
    }
}
void quad(Mesh& out,Vec a,Vec b,Vec c,Vec d,Color color,Material material=Material::flat,
          SurfaceFinish finish=SurfaceFinish::none) {
    triangle(out,a,b,c,color,material,finish);triangle(out,a,c,d,tint(color,.94f),material,finish);
}

Color coastal_water(float elevation) {
    constexpr auto deep=rgb(0x287aa2), shallows=rgb(0x45cabb);
    const auto depth=std::clamp((elevation+68.f)/68.f,0.f,1.f);
    return {std::lerp(deep.r,shallows.r,depth),std::lerp(deep.g,shallows.g,depth),std::lerp(deep.b,shallows.b,depth)};
}
void stone(Mesh& out,Vec center,Vec size,Color color) {
    const auto top=center+Vec{size.x*.17f,size.y,0},bottom=center-Vec{0,size.y,0};
    const std::array<Vec,4> sides{{{size.x,0,0},{0,0,size.z},{-size.x,0,0},{0,0,-size.z}}};
    for(unsigned i=0;i<4;++i) {
        const auto a=center+sides[i],b=center+sides[(i+1)%4];
        triangle(out,top,a,b,tint(color,1-.08f*i));
        triangle(out,bottom,b,a,tint(color,.68f+.06f*i));
    }
}
float noise(unsigned x) {
    x=(x^(x>>16))*0x7feb352du;x=(x^(x>>15))*0x846ca68bu;
    return float((x^(x>>16))&1023)/1023;
}

void ring(Mesh& out,Vec center,Vec axis,float radius,float thickness,Color c0,Color c1,float rotation=0) {
    constexpr unsigned sides=36;
    const auto right=unit(cross(Vec{0,1,0},axis)),up=cross(axis,right);
    const auto edge=[&](unsigned i,float r,float depth) {
        const auto angle=tau*i/sides+rotation;
        return center+(right*std::cos(angle)+up*std::sin(angle))*r+axis*depth;
    };
    for(unsigned i=0;i<sides;++i) {
        const auto c=i%6<3?c0:c1;
        const auto a=edge(i,radius,0),b=edge(i+1,radius,0);
        const auto d=edge(i,radius+thickness,-3),e=edge(i+1,radius+thickness,-3);
        quad(out,a,b,e,d,c,Material::flat,SurfaceFinish::illuminated_sign);
        quad(out,d,e,edge(i+1,radius+thickness,5),edge(i,radius+thickness,5),tint(c,.60f));
    }
}

void surge_ring(Mesh& out,const srf::flight::Gate& gate,float time) {
    const auto side=unit(cross(Vec{0,1,0},gate.direction));
    const Vec up{0,1,0};
    ring(out,gate.center,gate.direction,gate.radius,7.f,rgb(0xff9a34),rgb(0xffed9b),time*1.8f);
    for(unsigned i=0;i<4;++i) {
        const auto angle=tau*i/4-time*2.7f;
        const auto radial=side*std::cos(angle)+up*std::sin(angle);
        const auto tangent=side*(-std::sin(angle))+up*std::cos(angle);
        const auto tip=gate.center+radial*(gate.radius+10.f);
        const auto root=tip+radial*26.f;
        quad(out,tip,root+tangent*12.f,root+radial*11.f,root-tangent*12.f,
             rgb(i%2?0xa9ffff:0xf9edaa),Material::flat,SurfaceFinish::illuminated_sign);
    }
}

void box(Mesh& out,Vec lo,Vec hi,Color side,Color roof,Material material=Material::flat) {
    const Vec a{lo.x,hi.y,lo.z},b{hi.x,hi.y,lo.z},c{hi.x,hi.y,hi.z},d{lo.x,hi.y,hi.z};
    quad(out,a,b,c,d,roof,material);
    quad(out,a,b,{hi.x,lo.y,lo.z},lo,side,material);
    quad(out,b,c,{hi.x,lo.y,hi.z},{hi.x,lo.y,lo.z},tint(side,.74f),material);
    quad(out,c,d,{lo.x,lo.y,hi.z},{hi.x,lo.y,hi.z},tint(side,.91f),material);
    quad(out,d,a,lo,{lo.x,lo.y,hi.z},tint(side,.81f),material);
}

void race_banner(Mesh& out,Vec center,Vec axis,float width,race_banner_art::Theme theme) {
    const auto pixels=race_banner_art::height(theme);
    const auto height=width*pixels/race_banner_art::width;
    const auto right=unit(cross(Vec{0,1,0},axis));
    for(float face:{-1.f,1.f}) {
        const auto vertex=[&](float x,float y,float u,float v) {
            const auto p=(center-right*(x*face)+Vec{0,y,0}+axis*(face*height*.012f))*scale;
            GpuVertex result{p.x,p.y,p.z,1,1,1,u,v,1};
            result.finish=SurfaceFinish::illuminated_sign;
            return result;
        };
        for(unsigned tile=0;tile<2;++tile) {
            const auto left=(float(tile)-1)*width*.5f,right_edge=left+width*.5f;
            constexpr auto texel=1.f/race_banner_art::tile_width;
            const auto top=(tile*pixels+.5f)*texel,bottom=((tile+1)*pixels-.5f)*texel;
            const std::array corners{
                vertex(left,-height*.5f,.5f*texel,bottom),vertex(right_edge,-height*.5f,1-.5f*texel,bottom),
                vertex(right_edge,height*.5f,1-.5f*texel,top),vertex(left,height*.5f,.5f*texel,top)
            };
            for(unsigned index:{0,1,2,0,2,3})out.push_back(corners[index]);
        }
    }
}

void air_start_finish(Mesh& out,const srf::flight::Gate& gate,float time,bool active) {
    const auto side=unit(cross(Vec{0,1,0},gate.direction));
    const Vec up{0,1,0};
    const auto span=gate.radius+24.f;
    const auto top=gate.radius+40.f;
    ring(out,gate.center,gate.direction,gate.radius,7.f,rgb(active?0xffbc47:0xf2e5a6),rgb(0x38a9bb));
    race_banner(out,gate.center+up*top,gate.direction,2*span,race_banner_art::Theme::caldera);
    for(float sign:{-1.f,1.f}) {
        const auto pod=gate.center+side*(sign*span)-up*20;
        const auto cap=pod+up*(top+43.f);
        const auto spread=side*1.7f,depth=gate.direction*1.7f;
        quad(out,pod-spread,pod+spread,cap+spread,cap-spread,rgb(0xbdd9d7),Material::metal);
        quad(out,pod-depth,pod+depth,cap+depth,cap-depth,rgb(0x587a83),Material::metal);
        stone(out,pod,{12,16,12},rgb(0x357486));
        stone(out,pod-up*7,{9,6,9},rgb(active?0xffb94f:0x9de5d8));
        const auto tail=cap+side*(sign*27.f)+gate.direction*(5.f*std::sin(time*4.f+sign));
        quad(out,cap,tail,tail-up*10,cap-up*15,rgb(0xe4664f),Material::flat,SurfaceFinish::illuminated_sign);
    }
}

void village(Mesh& out,const Course& course) {
    constexpr std::array<Vec,10> homes{{
        {-91,0,-12},{-42,0,-40},{12,0,-49},{55,0,-70},{105,0,-74},
        {-113,0,36},{-60,0,28},{-11,0,11},{39,0,-13},{87,0,-24}
    }};
    constexpr std::array<unsigned,5> roofs{0xc55a40,0x426e83,0xdf9a42,0xa84a43,0x539294};
    for(unsigned i=0;i<homes.size();++i) {
        auto p=Course::village+homes[i];
        p.y=std::max(3.f,course.altitude(p.x,p.z));
        const auto w=12+7*noise(i+239),d=8+6*noise(i+410),wall=10+6*noise(i+62);
        const auto coast_color=rgb(i%2?0xefe0b0:0xd9c699);
        box(out,p+Vec{-w,-4,-d},p+Vec{w,wall,d},coast_color,coast_color,Material::sand);
        const auto roof=rgb(roofs[i%roofs.size()]);
        const auto peak=wall+8;
        const auto top_left=p+Vec{-w-2,peak,0},top_right=p+Vec{w+2,peak,0};
        quad(out,p+Vec{-w-2,wall,-d-2},p+Vec{w+2,wall,-d-2},top_right,top_left,roof,Material::metal);
        quad(out,top_left,top_right,p+Vec{w+2,wall,d+2},p+Vec{-w-2,wall,d+2},tint(roof,.76f),Material::metal);
        triangle(out,p+Vec{-w,wall,-d},top_left,p+Vec{-w,wall,d},coast_color);
        triangle(out,p+Vec{w,wall,d},top_right,p+Vec{w,wall,-d},tint(coast_color,.82f));
        for(float x:{-w*.52f,w*.34f})
            quad(out,p+Vec{x,4,-d-.1f},p+Vec{x+4,4,-d-.1f},p+Vec{x+4,9,-d-.1f},p+Vec{x,9,-d-.1f},rgb(0x467687));
    }
    constexpr float pier_x=-835,pier_z=-1030;
    const auto pier_y=std::max(6.f,course.altitude(pier_x,pier_z)+1.f);
    box(out,{pier_x-8,pier_y-3,pier_z-158},{pier_x+8,pier_y,pier_z},rgb(0x794f39),rgb(0xb3865b));
    box(out,{pier_x-38,pier_y-3,pier_z-158},{pier_x+38,pier_y,pier_z-140},rgb(0x784736),rgb(0xb58d5d));
    for(int i=14;i<152;i+=25)for(float edge:{-7.f,7.f}) {
        const Vec post{pier_x+edge,0,pier_z-i};
        box(out,post+Vec{-1.5f,-2,-1.5f},post+Vec{1.5f,pier_y+2,1.5f},rgb(0x65443c),rgb(0xce9a66));
    }
    for(float side:{-1.f,1.f})for(float along:{-82.f,-115.f}) {
        const Vec hull{pier_x+side*22,2,pier_z+along};
        quad(out,hull+Vec{-4,0,-9},hull+Vec{4,0,-9},hull+Vec{5,0,6},hull+Vec{-5,0,6},rgb(0xe4cc9d));
        triangle(out,hull+Vec{-5,0,6},hull+Vec{5,0,6},hull+Vec{0,1,13},rgb(0xe26648));
        box(out,hull+Vec{-3,0,-6},hull+Vec{3,5,0},rgb(0xe8ddbb),rgb(side>0?0x386f89:0xaa5650));
    }
}

void carrier(Mesh& out) {
    constexpr std::array<float,6> stations{-285,-236,-151,150,236,285};
    const auto place=[](float x,float y,float z){return Course::carrier+Vec{x,y,z};};
    for(unsigned i=1;i<stations.size();++i) {
        const auto a=stations[i-1],b=stations[i];
        const auto w=Course::carrier_half_width(Course::carrier.x+a),v=Course::carrier_half_width(Course::carrier.x+b);
        quad(out,place(a,Course::carrier_deck,-w),place(a,Course::carrier_deck,w),
            place(b,Course::carrier_deck,v),place(b,Course::carrier_deck,-v),rgb(0x3c5968),Material::metal);
        for(float side:{-1.f,1.f}) {
            quad(out,place(a,Course::carrier_deck,side*w),place(b,Course::carrier_deck,side*v),
                place(b,26,side*v*.96f),place(a,26,side*w*.96f),rgb(0xd0d8c6),Material::metal);
            quad(out,place(a,26,side*w*.96f),place(b,26,side*v*.96f),
                place(b,4,side*v*.62f),place(a,4,side*w*.62f),rgb(0x445464),Material::metal);
        }
    }
    constexpr float deck=Course::carrier_deck+.3f;
    for(int i=-190;i<200;i+=38)
        quad(out,place(i,deck,-7),place(i+23,deck,-7),place(i+23,deck,-4),place(i,deck,-4),rgb(0xf1d17d));
    for(float side:{-1.f,1.f})for(int i=-224;i<=224;i+=28) {
        const auto w=Course::carrier_half_width(Course::carrier.x+i)-5;
        quad(out,place(i,deck,side*w),place(i+9,deck,side*w),
            place(i+9,deck,side*(w-3)),place(i,deck,side*(w-3)),rgb(0x6ce1ea));
    }
    for(int i:{-163,4,180}) {
        const Vec edge=place(i,deck,26);
        ring(out,edge,{0,1,0},19,2,rgb(0x88dde2),rgb(0xe0f3db));
    }
    box(out,place(49,Course::carrier_deck,32),place(117,64,66),rgb(0xacc5c5),rgb(0xe4e5cf),Material::metal);
    box(out,place(62,64,37),place(109,79,61),rgb(0x3a8196),rgb(0xa6c3c4));
    box(out,place(80,79,47),place(83,95,50),rgb(0x6c919b),rgb(0xa0e3de));
    for(float side:{-1.f,1.f})for(int i=1;i<=5;++i){
        const auto a=place(-253-i*19,.7f,side*(21+i*9));
        quad(out,a,a+Vec{-48,0,side*13},a+Vec{-27,0,side*16},a+Vec{12,0,side*2},rgb(0x73bcc8));
    }
}

constexpr int terrain_tile=58;

float rendered_ground(const Course& course,float x,float z) {
    const auto left=std::floor(x/terrain_tile)*terrain_tile,front=std::floor(z/terrain_tile)*terrain_tile;
    const auto u=(x-left)/terrain_tile,v=(z-front)/terrain_tile;
    const auto base=course.altitude(left,front),opposite=course.altitude(left+terrain_tile,front+terrain_tile);
    if(u<=v)return base*(1-v)+course.altitude(left,front+terrain_tile)*(v-u)+opposite*u;
    return base*(1-u)+course.altitude(left+terrain_tile,front)*(u-v)+opposite*v;
}

void waterfall(Mesh& out,const Course& course) {
    const auto lake=Course::lake;
    constexpr unsigned pieces=44;
    const auto shore=[&](unsigned i,float scale) {
        const float a=tau*i/pieces;
        return lake+Vec{std::cos(a)*Course::lake_radius_x*scale,0,std::sin(a)*Course::lake_radius_z*scale};
    };
    for(unsigned i=0;i<pieces;++i) {
        const auto a=shore(i,1),b=shore(i+1,1),c=shore(i+1,.78f),d=shore(i,.78f);
        quad(out,a,b,c,d,rgb(0x41bdbb),Material::water);
        triangle(out,lake,d,c,tint(rgb(0x278e9d),.98f+.06f*noise(i+80)),Material::water);
    }
    constexpr std::array<Vec,7> stream{{
        {733,0,799},{766,0,764},{797,0,745},{818,0,727},
        {827,0,712},{847,0,697},{874,0,684}
    }};
    constexpr std::array<float,7> widths{7,9,13,16,19,21,28};
    const auto row=[&](std::size_t i,float t,float lateral) {
        auto p=stream[i]+(stream[i+1]-stream[i])*t+
            Vec{.65f,0,.76f}*(lateral*std::lerp(widths[i],widths[i+1],t));
        p.y=std::max(lake.y+1,rendered_ground(course,p.x,p.z)+4.f);
        return p;
    };
    for(std::size_t i=0;i+1<stream.size();++i) {
        for(unsigned j=0;j<12;++j) {
            const auto t=j/12.f,u=(j+1)/12.f;
            for(unsigned k=0;k<8;++k) {
                const auto a=k/4.f-1,b=(k+1)/4.f-1;
                const auto color=k==2 || k==5?rgb(0xdff9f3):rgb(0x99dadb);
                quad(out,row(i,t,a),row(i,t,b),row(i,u,b),row(i,u,a),color,Material::water);
            }
        }
    }
    for(unsigned i=0;i<11;++i) {
        const auto p=stream.back()+Vec{6+noise(i+12)*42,lake.y+.7f,(noise(i+47)-.5f)*47};
        quad(out,p,p+Vec{11,0,-1},p+Vec{14,0,2},p+Vec{2,0,3},rgb(0xafeee3));
    }
}

void animate_waterfall(Mesh& out,float time) {
    for(unsigned i=0;i<13;++i) {
        const auto t=std::fmod(time*.85f+noise(i+197),1.f);
        const Vec foam{875+53*t,Course::lake.y+1,684-28*t+(noise(i+284)-.5f)*43};
        const auto color=tint(rgb(0xc9f0e2),1-.27f*t);
        quad(out,foam,foam+Vec{7+9*t,0,-6},foam+Vec{11+9*t,0,-6},foam+Vec{3,0,0},color);
    }
}

constexpr unsigned bore_faces=36;

void portal_face(Mesh& out,std::array<Vec,4> face,const std::array<Vec,bore_faces>& rim,Color shade) {
    std::vector<Vec> inside(face.begin(),face.end()),outer,inner;
    for(unsigned i=0;i<rim.size() && !inside.empty();++i) {
        const auto corner=rim[i],edge=rim[(i+1)%rim.size()]-corner;
        const auto side=[&](Vec p){return edge.x*(p.y-corner.y)-edge.y*(p.x-corner.x);};
        outer.clear();inner.clear();
        auto previous=inside.back();
        auto before=side(previous);
        for(const auto point:inside) {
            const auto after=side(point);
            if((before<0)!=(after<0)) {
                const auto intersection=previous+(point-previous)*(before/(before-after));
                outer.push_back(intersection);inner.push_back(intersection);
            }
            (after<0?outer:inner).push_back(point);
            previous=point;before=after;
        }
        for(std::size_t j=2;j<outer.size();++j)
            triangle(out,outer.front(),outer[j-1],outer[j],shade,Material::rock);
        inside.swap(inner);
    }
}

Mesh island(const Course& course) {
    Mesh out;
    constexpr int sea=11400;
    quad(out,{-sea,0,-sea},{-sea,0,sea},{sea,0,sea},{sea,0,-sea},rgb(0x287aa2),Material::water);
    // Shallow water follows the same coastline as the heightfield.
    constexpr int tile=terrain_tile;
    // Sample past the shallow-water fade on all sides of the island.
    constexpr int extent=48;
    const auto land=[&](Vec a,Vec b,Vec c,unsigned key) {
        const auto mid=(a+b+c)*(1.f/3);
        if(std::max({a.y,b.y,c.y})<-68)return;
        const auto rim=std::hypot(mid.x-Course::crater.x,mid.z-Course::crater.z);
        const auto normal=unit(cross(b-a,c-a));
        const auto material=mid.y<20?Material::sand:
            rim<120 || mid.y>345 || std::abs(normal.y)<.62f?Material::rock:Material::grass;
        const Color shade=material==Material::sand?rgb(0xe6cc89):rim<120?rgb(0xea4b24):
            mid.y>345?rgb(0x654b4f):material==Material::rock?rgb(0x987651):mid.y>180?rgb(0x567d40):rgb(0x398451);
        const auto light=.86f+.10f*std::abs(normal.y)+.11f*dot(normal,unit(Vec{-.6f,.7f,-.2f}));
        if(std::min({a.y,b.y,c.y})<0) {
            for(const auto p:{a,b,c}) {
                const auto color=coastal_water(p.y);
                out.push_back({p.x*scale,.5f*scale,p.z*scale,color.r,color.g,color.b,p.x,p.z,float(Material::water)});
            }
        }
        if(std::max({a.y,b.y,c.y})>0)triangle(out,a,b,c,tint(shade,light*(.88f+.22f*noise(key))),material);
    };
    constexpr unsigned cave_detail=8;
    static_assert(int(Course::entrance.z)%tile==0 && int(Course::outlet.z)%tile==0);
    constexpr std::array mouths{Course::entrance,Course::outlet};
    std::array<std::array<Vec,bore_faces>,2> rims{};
    for(unsigned end=0;end<mouths.size();++end)for(unsigned i=0;i<bore_faces;++i)
        rims[end][i]=course.tunnel_wall(float(end),tau*i/bore_faces);
    const auto near_bore=[&](float x,float z) {
        for(const auto mouth:mouths)
            if(z<=mouth.z && z+tile>=mouth.z && std::abs(x+tile*.5f-mouth.x)<330)return true;
        const auto along=course.tunnel_progress({x+tile*.5f,course.gates[Course::tunnel_in].center.y,z+tile*.5f});
        const auto center=course.tunnel_center(std::clamp(along,0.f,1.f));
        return along>-.16f && along<1.17f && std::abs(x+tile*.5f-center.x)<166;
    };
    for(int j=-extent;j<extent;++j)for(int i=-extent;i<extent;++i) {
        const auto x=float(i*tile),z=float(j*tile);
        const bool ridge=z>=Course::entrance.z && z<Course::outlet.z;
        const auto sample=[&](float px,float pz) {return Vec{px,course.terrain_height(px,pz,ridge),pz};};
        const auto a=sample(x,z);
        const auto key=unsigned((j+extent)*(extent*2)+i+extent);
        // Both sides of a mouth use the same x subdivision as its rock face.
        const unsigned detail=near_bore(x,z)?cave_detail:1u;
        const auto step=float(tile)/detail;
        for(unsigned end=0;end<mouths.size();++end)if(z==mouths[end].z) {
            for(unsigned u=0;u<detail;++u) {
                const auto left=x+u*step,right=left+step;
                const auto bottom=[&](float px){return Vec{px,course.terrain_height(px,z,false),z};};
                const auto top=[&](float px){return Vec{px,course.terrain_height(px,z,true),z};};
                const auto a=bottom(left),b=bottom(right),c=top(right),d=top(left);
                if(c.y<=b.y && d.y<=a.y)continue;
                const auto shade=tint(rgb(0x826b5b),.92f+.15f*noise(key+u));
                if(right<mouths[end].x-Course::tunnel_radius || left>mouths[end].x+Course::tunnel_radius)
                    quad(out,a,b,c,d,shade,Material::rock);
                else portal_face(out,{a,b,c,d},rims[end],shade);
            }
        }
        if(detail==1) {
            const std::array<Vec,4> corners{a,sample(x,z+tile),sample(x+tile,z+tile),sample(x+tile,z)};
            const std::array<bool,4> fine_edges{near_bore(x-tile,z),near_bore(x,z+tile),
                near_bore(x+tile,z),near_bore(x,z-tile)};
            if(std::any_of(fine_edges.begin(),fine_edges.end(),[](bool fine){return fine;})) {
                // Sample both sides of each shared edge to keep the cliff mesh closed.
                const auto center=(corners[0]+corners[2])*.5f;
                for(unsigned edge=0;edge<corners.size();++edge) {
                    const auto from=corners[edge],to=corners[(edge+1)%corners.size()];
                    const unsigned count=fine_edges[edge]?cave_detail:1u;
                    auto previous=from;
                    for(unsigned k=1;k<=count;++k) {
                        const auto point=from+(to-from)*(float(k)/count);
                        const auto next=sample(point.x,point.z);
                        land(center,previous,next,key*2+edge/2);
                        previous=next;
                    }
                }
                continue;
            }
        }
        for(unsigned v=0;v<detail;++v)for(unsigned u=0;u<detail;++u) {
            const auto left=x+u*step,right=left+step,front=z+v*step,back=front+step;
            const auto p=sample(left,front),q=sample(left,back),r=sample(right,back),s=sample(right,front);
            land(p,q,r,key*2);land(p,r,s,key*2+1);
        }
        if(key%9==0 && a.y<-16 && a.y>-90) {
            const auto wav=a+Vec{-8*noise(key+8),1.f-a.y,0};
            quad(out,wav,wav+Vec{0,0,2.4f},wav+Vec{20,0,4},wav+Vec{25,0,0},rgb(0x76c4c6));
        }
    }
    // The inside bore shares every edge vertex with the opening in the cliff face.
    constexpr unsigned faces=bore_faces,sections=28;
    for(unsigned i=0;i<faces;++i) {
        const auto a=tau*i/faces,b=tau*(i+1)/faces;
        for(unsigned section=0;section<sections;++section) {
            const auto p=float(section)/sections,q=float(section+1)/sections;
            const auto light=.64f+.37f*std::pow(std::abs(2*p-1),3.f);
            quad(out,course.tunnel_wall(p,a),course.tunnel_wall(p,b),course.tunnel_wall(q,b),course.tunnel_wall(q,a),
                tint(rgb(i<18?0x726160:0x5d4e4b),light*(.88f+.19f*noise(i+section*23))),Material::rock);
        }
    }
    village(out,course);
    carrier(out);
    waterfall(out,course);
    // Palm clusters sit away from the rings and mark the low shoreline.
    for(unsigned i=0;i<180;++i) {
        const auto a=tau*noise(i*3+80);
        const auto r=1130+noise(i*3+81)*420;
        Vec base{r*std::cos(a),0,r*.86f*std::sin(a)};
        base.y=course.altitude(base.x,base.z);
        if(base.y<14 || base.y>92)continue;
        const auto h=24+20*noise(i+39);
        const auto head=base+Vec{8*std::cos(a),h,10*std::sin(a)};
        quad(out,base+Vec{-2,0,0},base+Vec{2,0,0},head+Vec{1,0,0},head,rgb(0x7d5530));
        quad(out,base+Vec{0,0,-2},base+Vec{0,0,2},head+Vec{0,0,1},head,rgb(0x97683c));
        for(unsigned j=0;j<6;++j) {
            const auto a2=tau*j/6+a;
            const Vec side2{std::cos(a2),0,std::sin(a2)},across{-side2.z,0,side2.x};
            const auto palm=head+side2*12.f+Vec{0,5,0};
            quad(out,head,palm+across*4,head+side2*22.f+Vec{0,-4,0},palm-across*4,rgb(j%2?0x286947:0x44944d));
        }
    }
    for(unsigned i=0;i<12;++i) {
        const auto a=tau*i/12;
        const Vec cloud{4100*std::cos(a),830+180*noise(i+31),4100*std::sin(a)};
        for(unsigned j=0;j<4;++j)
            stone(out,cloud+Vec{float(j)*95,20*noise(i+j),40*noise(i+j+3)},{130,38,86},rgb(0xc3eeec));
    }
    return out;
}

constexpr std::array<unsigned,5> jet_markings{0xed6946,0x52c985,0x9b75e2,0xf5b943,0xff3e61};

void jet(Mesh& out,const srf::flight::Craft& craft,unsigned livery=0) {
    const auto nose=srf::flight::forward(craft.yaw,craft.pitch);
    const Vec lateral{std::cos(craft.yaw),0,-std::sin(craft.yaw)};
    const auto vertical=cross(nose,lateral);
    const auto right=lateral*std::cos(craft.bank)+vertical*std::sin(craft.bank);
    const auto up=cross(nose,right);
    const auto body=[&](Vec v){return craft.position+right*v.x+up*v.y+nose*v.z;};
    const auto face=[&](Vec a,Vec b,Vec c,unsigned color){triangle(out,body(a),body(b),body(c),rgb(color));};
    const auto panel=[&](Vec a,Vec b,Vec c,Vec d,unsigned color){quad(out,body(a),body(b),body(c),body(d),rgb(color));};
    constexpr Vec tip{0,-.8f,13},a{-2.45f,0,-7},b{2.45f,0,-7},peak{0,2.8f,-4},hull{0,-2.5f,-5};
    face(tip,a,peak,0xd3e0da);face(tip,peak,b,0x8dbdc7);face(tip,hull,a,0x3d6477);face(tip,b,hull,0x33536c);
    face(a,hull,b,0x5e7183);face(a,b,peak,0x94b6bc);
    face({0,2.76f,-4},{-1.42f,1.3f,3.8f},{0,1.42f,7},0x135e81);
    face({0,2.8f,-4},{0,1.42f,7},{1.42f,1.3f,3.8f},0x1d8fa1);
    for(int side:{-1,1}) {
        const float k=float(side);
        panel({k*1.6f,.3f,2},{k*13,-1.7f,-5},{k*10,-1.8f,-9},{k*2,.1f,-6.8f},livery==4?0x672c43:side>0?0xd9e4dc:0xacd1d1);
        panel({k*10,-1.65f,-3.3f},{k*13,-1.61f,-5},{k*10,-1.71f,-9},{k*8,-1.16f,-8.4f},jet_markings[livery]);
        panel({k*3.1f,1.15f,-3},{k*5.7f,1.1f,-4},{k*5.8f,1.3f,-9},{k*3,1.7f,-8},0x84b0b7);
        panel({k*5.7f,1.1f,-4},{k*5.8f,1.3f,-9},{k*5.8f,-1.2f,-10},{k*5.7f,-1,-4},0x44576f);
        panel({k*3,1.7f,-8},{k*5.8f,1.3f,-9},{k*5.8f,-1.2f,-10},{k*3,-1.2f,-9},0x2d394e);
        face({k*3.5f,1.5f,-7},{k*5.3f,5,-11},{k*5.2f,1.1f,-11},0xc5dddc);
        const auto flare=craft.boosting?-35.f:-14.f;
        triangle(out,body({k*3.4f,.9f,-9.6f}),body({k*5.45f,.8f,-10}),body({k*4.4f,0,flare}),
            rgb(0xffaf63),Material::flat,SurfaceFinish::rocket_exhaust);
        triangle(out,body({k*3.4f,-.8f,-9.6f}),body({k*4.4f,0,flare}),body({k*5.45f,-.7f,-10}),
            rgb(0x57e0ff),Material::flat,SurfaceFinish::rocket_exhaust);
    }
}

void boost_pickup(Mesh& out,Vec center,float time,bool shield=false) {
    const auto angle=time*2.7f;
    const Vec right{std::cos(angle),0,std::sin(angle)};
    const Vec across{-right.z,0,right.x};
    const std::array<Vec,4> sides{right*13,across*13,right*-13,across*-13};
    const auto top=center+Vec{0,16,0},bottom=center-Vec{0,16,0};
    for(unsigned i=0;i<4;++i) {
        const auto a=center+sides[i],b=center+sides[(i+1)%4];
        const auto high=shield?rgb(i%2?0x91f5ff:0xdefeff):rgb(i%2?0xf8a1fa:0xfedafa);
        const auto low=shield?rgb(i%2?0x1675cb:0x49b8f5):rgb(i%2?0xb645d7:0xf358e8);
        triangle(out,top,a,b,high,Material::flat,SurfaceFinish::illuminated_sign);
        triangle(out,bottom,b,a,low,Material::flat,SurfaceFinish::illuminated_sign);
    }
    for(const auto side:{right,across}) {
        const auto a=center-side*21,b=center+side*21;
        const auto up=Vec{0,23,0};
        quad(out,a+up,center+up*.7f,b+up,center+up*.91f,rgb(shield?0xa2efff:0xff9bf1),Material::flat,SurfaceFinish::illuminated_sign);
    }
}

void pickup_trail(Mesh& out,Vec pickup,Vec craft,float time) {
    const auto along=craft-pickup;
    const auto side=unit(cross(Vec{0,1,0},along));
    for(unsigned i=0;i<5;++i) {
        const auto t=std::fmod(time*3.1f+i*.19f,1.f);
        const auto center=pickup+along*t;
        const auto radius=3.4f*(1.f-t);
        triangle(out,center-side*radius,center+side*radius,center+along*.065f,rgb(0xffb7f4),
            Material::flat,SurfaceFinish::illuminated_sign);
    }
}

void jet_water_effects(Mesh& out,const srf::flight::Run& pilot) {
    const auto newest=std::ranges::max_element(pilot.wake(),{},&srf::flight::WaterWake::tick);
    if(newest->tick && pilot.scene_ticks()-newest->tick<10 && !pilot.down_ticks()) {
        const auto fore=cross(newest->side,Vec{0,1,0});
        for(float sign:{-1.f,1.f}) {
            const auto across=newest->side*sign;
            const auto pressure=newest->position+Vec{0,.23f,0};
            const auto front=pressure+fore*13.f+across*3.f;
            const auto rear=pressure-fore*27.f+across*13.f;
            const auto paint=tint(rgb(0xecffff),.61f+.39f*newest->strength);
            quad(out,front-across*.6f,front+across*.9f,rear+across*3.5f,rear-across*3.5f,
                paint,Material::flat,SurfaceFinish::illuminated_sign);
        }
    }
    for(const auto& mark:pilot.wake()) {
        if(!mark.tick)continue;
        const auto age=float(pilot.scene_ticks()-mark.tick)/srf::flight::Run::rate;
        if(age>1.f)continue;
        const auto fore=cross(mark.side,Vec{0,1,0});
        for(float sign:{-1.f,1.f}) {
            const auto across=mark.side*sign;
            const auto width=2.2f+7.f*age;
            const auto foot=mark.position+across*(4.f+age*18.f);
            const auto paint=tint(rgb(0xe4ffff),.61f+.37f*mark.strength*(1.f-age));
            quad(out,foot-across*width,foot+across*width,foot+across*(width+5.f)-fore*12.f,
                foot-across*(width-1.6f)-fore*12.f,paint,Material::flat,SurfaceFinish::illuminated_sign);
        }
    }
    if(const auto& splash=pilot.water_impact()) {
        const auto age=float(pilot.scene_ticks()-splash->tick)/srf::flight::Run::rate;
        if(age>1.f)return;
        for(unsigned i=0;i<24;++i) {
            const auto angle=tau*i/24;
            const Vec ray{std::cos(angle),0,std::sin(angle)},side{-ray.z,0,ray.x};
            const auto reach=7.f+(32.f+23.f*noise(i+9))*age;
            const auto base=splash->position+ray*reach+Vec{0,.48f,0};
            const auto height=(11.f+22.f*noise(i+90))*4.f*age*(1-age)*(1-age);
            const auto paint=tint(rgb(i%3?0xbcecff:0xe9ffff),1.f-age*.62f);
            triangle(out,base-side*(2.5f+age*2),base+side*(2.5f+age*2),
                base+ray*5.f+Vec{0,height,0},paint,Material::flat,SurfaceFinish::illuminated_sign);
        }
    }
}

void ground_crash(Mesh& out,const srf::flight::Run& pilot) {
    const auto& impact=pilot.ground_impact();
    if(!impact)return;
    const auto age=float(pilot.scene_ticks()-impact->tick)/srf::flight::Run::rate;
    const auto center=impact->position;
    for(unsigned i=0;i<7;++i) {
        const auto rise=age*(11.f+33.f*noise(i+430))+i*3.f;
        const auto drift=Vec{(noise(i+19)-.5f)*22.f,(noise(i+72)-.5f)*5.f,(noise(i+99)-.5f)*18.f};
        const auto size=(4.f+8.f*noise(i+3))*(.8f+1.6f*age);
        const auto color=i%2?rgb(0x47434a):rgb(0x302b34);
        stone(out,center+drift+Vec{age*12.f,rise,age*9.f},{size,size*.93f,size},tint(color,1.f-age*.25f));
    }
    for(unsigned i=0;i<15;++i) {
        const auto angle=tau*i/15.f;
        const Vec ray{std::cos(angle),0,std::sin(angle)},side{-ray.z,0,ray.x};
        const auto flicker=.8f+.2f*std::sin(age*45.f+i*2.7f);
        const auto base=center+ray*(3.f+18.f*noise(i+14))+Vec{0,1.f,0};
        const auto height=(27.f-17.f*age)*(1.f-.52f*noise(i+3))*flicker;
        triangle(out,base-side*5.f,base+side*5.f,base+ray*7.f+Vec{0,height,0},
            rgb(i%3?0xff751d:0xffe6a2),Material::flat,SurfaceFinish::illuminated_sign);
        if(age<.4f) {
            const auto spark=center+ray*(8.f+age*113.f)+Vec{0,age*(53.f+noise(i)*91.f),0};
            triangle(out,spark-side*1.1f,spark+side*1.1f,spark+ray*7.f+Vec{0,2,0},
                rgb(0xffcc79),Material::flat,SurfaceFinish::illuminated_sign);
        }
    }
}

void knockout_burst(Mesh& out,const srf::flight::Run& pilot) {
    const auto age=1.f-float(pilot.down_ticks())/srf::flight::Run::respawn_delay;
    if(age>.48f)return;
    const auto center=pilot.craft().position;
    for(unsigned i=0;i<14;++i) {
        const auto angle=tau*i/14.f;
        const Vec side{std::cos(angle),0,std::sin(angle)};
        const Vec rise=side+Vec{0,2.f*noise(i+71)-1.f,0};
        const auto point=center+rise*(10.f+age*61.f);
        const auto color=tint(rgb(i%3==0?0xfff0ac:0xf37c39),1.f-age);
        triangle(out,point-side*2.7f,point+side*2.7f,point+rise*12.f+Vec{0,4,0},
            color,Material::flat,SurfaceFinish::illuminated_sign);
    }
}

void laser_pulse(Mesh& out,const srf::flight::Pulse& pulse) {
    const auto age=srf::flight::Run::pulse_lifetime-pulse.ticks_left;
    const auto up=cross(pulse.direction,pulse.right);
    const auto tip=pulse.head,base=tip-pulse.direction*std::min(30.f,6.4f*age);
    quad(out,base-pulse.right*1.6f,base+pulse.right*1.6f,tip+pulse.right*.65f,tip-pulse.right*.65f,
         rgb(0x99ffcc),Material::flat,SurfaceFinish::illuminated_sign);
    quad(out,base-up*1.6f,base+up*1.6f,tip+up*.65f,tip-up*.65f,
         rgb(0xd0ffff),Material::flat,SurfaceFinish::illuminated_sign);
}

void energy_splash(Mesh& out,const srf::flight::Impact& impact) {
    const auto age=1.f-float(impact.ticks_left)/srf::flight::Run::impact_lifetime;
    const auto center=impact.point+impact.normal*(.5f+age*(impact.on_pilot?3.f:7.f));
    const auto vertical=std::abs(impact.normal.y)>.9f?Vec{1,0,0}:Vec{0,1,0};
    const auto right=unit(cross(vertical,impact.normal)),up=cross(impact.normal,right);
    const auto size=impact.on_pilot?.48f:1.f;
    const auto radius=(3+age*19)*size;
    const auto width=(1.6f*(1-age)+.12f)*size;
    const auto color=tint(rgb(impact.on_pilot?0xffdc54:0x8cf5ff),1-.76f*age);
    constexpr unsigned facets=12;
    for(unsigned i=0;i<facets;++i) {
        const auto a=tau*i/facets,b=tau*(i+1)/facets;
        const auto u=right*std::cos(a)+up*std::sin(a),v=right*std::cos(b)+up*std::sin(b);
        quad(out,center+u*radius,center+v*radius,center+v*(radius+width),center+u*(radius+width),
            color,Material::flat,SurfaceFinish::illuminated_sign);
        if(i%2==0) {
            const auto spark=center+u*(radius*(1.15f+.32f*noise(i)));
            triangle(out,spark-up*width,spark+right*width,spark+u*(3.5f*(1-age)*size),color,
                Material::flat,SurfaceFinish::illuminated_sign);
        }
    }
}

void eruption(Mesh& out,const Course& course,float time) {
    const auto crater=Course::crater;
    const float floor=course.altitude(crater.x,crater.z);
    for(unsigned i=0;i<19;++i) {
        const auto t=std::fmod(time*.37f+noise(i+18),1.f);
        const auto p=crater+Vec{24+t*265+std::sin(t*12+i)*(14+t*38),floor+32+t*446,
                                  -22-t*150+std::cos(t*6+i)*(14+t*38)};
        const auto size=14+31*t;
        stone(out,p,{size*1.3f,size*.63f,size},tint(rgb(0x806f80),.76f+noise(i+5)*.43f));
    }
    for(unsigned i=0;i<23;++i) {
        const auto t=std::fmod(time*.76f+noise(i+42),1.f);
        const auto a=tau*noise(i+64);
        const auto spread=22+t*129;
        const Vec p{crater.x+24+std::cos(a)*spread,floor+33+410*t*(1-t),crater.z-35+std::sin(a)*spread};
        stone(out,p,{2,5,2},rgb(i%3==0?0xffdc77:0xf65830));
    }
}
}
}
