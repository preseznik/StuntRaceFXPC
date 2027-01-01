namespace {
namespace adv=srf::adventure;
// The same nine-pixel silhouettes appear above the roofs, on the maps and on the wheel.
constexpr unsigned dealer_icons[][7]{
    {0,0x07c,0x082,0x1ff,0x155,0x1ff,0x082},
    {0x010,0x018,0x01c,0x010,0x1ff,0x0fe,0x044},
    {0x010,0x010,0x038,0x1ff,0x010,0x038,0x054},
    {0x060,0x068,0x078,0x038,0x01c,0x00e,0x006}
};
constexpr unsigned dealer_paint[]{0xffb955,0x57dfda,0xd0abff,0xff8465};
class IslandScenery {
    using Point=adv::Point;
    struct Corner {Point p; double y; unsigned color=0;};
    const adv::Island& island;
    Point origin;
    double datum{};
    std::vector<unsigned> segments;
    std::vector<GpuVertex> vertices;
    std::vector<std::array<float,3>> lamps;
    void finish_from(std::size_t first,SurfaceFinish finish){
        for(auto& vertex:std::span(vertices).subspan(first))vertex.finish=finish;
    }
    adv::Roadside contacts_;
    // Public roads are separate from the native course's presentation mesh.
    // Keep only their top faces for tread placement, indexed in the same local frame.
    std::map<std::pair<int,int>,std::vector<RoadTriangle>> paving;
    std::vector<RoadTriangle> leaves;
    static int tile(double coord){return int(std::floor(coord/4096.));}
    void pave(Corner a,Corner b,Corner c,unsigned color){
        tri(a,b,c,color);
        const auto local=[&](Corner v){return std::array{v.p.x-origin.x,v.y-datum,v.p.z-origin.z};};
        const RoadTriangle t{local(a),local(b),local(c)};
        if(moving){leaves.push_back(t);return;}
        // Include the axles on both sides of a cell boundary.
        const auto [x0,x1]=std::minmax({t[0][0],t[1][0],t[2][0]});
        const auto [z0,z1]=std::minmax({t[0][2],t[1][2],t[2][2]});
        for(int x=tile(x0-400);x<=tile(x1+400);++x)
            for(int z=tile(z0-400);z<=tile(z1+400);++z)paving[{x,z}].push_back(t);
    }
    void pave(Corner a,Corner b,Corner c,Corner d,unsigned color){pave(a,b,c,color);pave(a,c,d,color);}
    struct Tree {
        Point p;
        double base,height;
        unsigned seed;
        bool pine;
        std::size_t first,count;
        enum Kind { tree,post,stone } kind=tree;
    };
    std::map<adv::TreeKey,Tree> trees;
    std::vector<GpuVertex> landscape;
    std::size_t applied_falls{};
    std::array<Corner,9> falls_lip{};
    bool has_falls=false;
    ray_shadows::Tree shadows;
    bool moving=false;
    static unsigned mix(unsigned a,unsigned b,double t) {
        t=std::clamp(t,0.,1.);
        const auto channel=[&](int shift){return unsigned(std::lerp(double((a>>shift)&255),double((b>>shift)&255),t))<<shift;};
        return channel(16)|channel(8)|channel(0);
    }
    void tri(Corner a,Corner b,Corner c,unsigned rgb=0) {
        const auto vertex=[&](Corner v){
            const auto color=rgb?rgb:v.color;
            return GpuVertex{float((v.p.x-origin.x)/island_render_radius),float((datum-v.y)/island_render_radius),float((v.p.z-origin.z)/island_render_radius),
                ((color>>16)&255)/255.f,((color>>8)&255)/255.f,(color&255)/255.f};
        };
        const auto av=vertex(a),bv=vertex(b),cv=vertex(c);
        vertices.insert(vertices.end(),{av,bv,cv});
        if(moving)vertices.insert(vertices.end(),{cv,bv,av});
    }
    void quad(Corner a,Corner b,Corner c,Corner d,unsigned rgb){tri(a,b,c,rgb);tri(a,c,d,rgb);}
    void box(Point p,double base,double w,double length,double height,unsigned wall,unsigned top,bool solid=true,
             SurfaceFinish finish=SurfaceFinish::none) {
        const auto first=vertices.size();
        const std::array<Point,4> edges{p+Point{-w,-length},p+Point{w,-length},p+Point{w,length},p+Point{-w,length}};
        for(unsigned i=0;i<4;++i){
            const auto a=edges[i],b=edges[(i+1)%4];
            if(solid && !moving && (height>=90 || (height>=35 && w>100)))
                contacts_.wall(a,b,base,base,height);
            quad({a,base},{b,base},{b,base-height},{a,base-height},i%2?wall:(wall&0xfefefe)/2+(wall&0xfcfcfc)/4);
        }
        quad({edges[0],base-height},{edges[1],base-height},{edges[2],base-height},{edges[3],base-height},top);
        if(finish!=SurfaceFinish::none)finish_from(first,finish);
    }
    void lamp(Point p,double y){
        box(p,y+12,38,53,24,0xffdfa1,0xc3b593,false,SurfaceFinish::headlight);
        lamps.push_back({float((p.x-origin.x)/island_render_radius),float((datum-y)/island_render_radius),
                         float((p.z-origin.z)/island_render_radius)});
    }
    void cone(Point p,double base,double radius,double height,unsigned color) {
        for(int i=0;i<6;++i){
            const auto at=[&](int n){return p+Point{std::sin(n*1.04719755)*radius,std::cos(n*1.04719755)*radius};};
            tri({at(i),base},{at(i+1),base},{p,base-height},i%2?color:(color&0xfefefe)/2+(color&0xfcfcfc)/4);
        }
    }
    bool visible(Point p,double range=78000.)const{return adv::distance(p,origin)<range;}
    static double basalt_fraction(Point p) {
        // The outer foothills are still sandstone. The ash beds darken steadily
        // over the last few kilometres, whichever pass the driver takes.
        const double t=std::clamp((710000.-adv::distance(p,adv::cinder_vent))/620000.,0.,1.);
        return t*t*(3.-2.*t);
    }
    Corner land(Point p) const {
        constexpr unsigned dark[]{0x738b67,0x75914c,0x385d48,0x78858b,0x638264,0xa66b4b,0x80866f};
        constexpr unsigned light[]{0xbab582,0xbec27b,0x799060,0xdbe2de,0x9ca679,0xe4aa74,0xaaa18a};
        const auto weights=island.biome_weights(p);
        const double meadow=.50+.27*std::sin(p.x/9600.+p.z/14400.)+.23*std::cos(p.z/5200.-p.x/12700.);
        const auto height=island.land_height(p);
        double r=0,g=0,b=0;
        for(unsigned i=0;i<adv::region_count;++i){
            unsigned color=mix(dark[i],light[i],meadow);
            if(i==adv::lower_vale){
                const double across=p.x*.82+p.z*.57,along=p.z*.82-p.x*.57;
                const auto field=hash(int(std::floor(across/11000)),int(std::floor(along/17500)));
                color=mix(color,field%3==0?0xc7ab69:field%3==1?0x9cad57:0x79934d,.46);
            }
            if(i==adv::whitecap)color=mix(color,0xf2f2e7,std::clamp((-height-7700.)/6100.+.3*(meadow-.5),0.,1.));
            if(i==adv::ember && weights[i]>0.)
                color=mix(color,mix(0x504b50,0x836354,meadow),basalt_fraction(p));
            if(i==adv::ember && adv::distance(p,adv::cinder_vent)<32000){
                const auto d=p-adv::cinder_vent;const auto a=std::atan2(d.z,d.x);
                const double ribs=.5+.5*std::cos(a*13.+std::sin(a*4)+height/4200.);
                color=mix(color,mix(0x484248,0xaf6950,ribs),std::clamp((32000.-std::hypot(d.x,d.z))/14000.,0.,1.));
            }
            r+=weights[i]*((color>>16)&255);g+=weights[i]*((color>>8)&255);b+=weights[i]*(color&255);
        }
        const unsigned color=(std::min(255u,unsigned(r))<<16)|(std::min(255u,unsigned(g))<<8)|std::min(255u,unsigned(b));
        const double sand=1.-std::clamp(island.shore_distance(p)/4800.,0.,1.);
        const auto grade=(island.land_height(p+Point{1800,900})-island.land_height(p-Point{1800,900}))/4000.;
        auto lit=grade>0?mix(color,0xeee3c5,std::min(.34,grade*.9)):mix(color,0x415365,std::min(.58,-grade*1.65));
        if(weights[adv::whitecap]>.2 && std::abs(grade)>.18)
            lit=mix(lit,0x6f777d,std::min(.6,(std::abs(grade)-.18)*1.8)*weights[adv::whitecap]);
        return {p,height,mix(lit,0xcbbb95,sand)};
    }
    void coastal_triangle(const std::array<Corner,3>& v,const std::array<bool,3>& sea) {
        // Clip the land and its cliff face at the actual coast. Adjacent triangles share the intersection.
        std::array<Corner,4> polygon{};
        std::array<Corner,2> edge{};
        unsigned count=0,crossings=0;
        for(unsigned i=0;i<3;++i){
            const unsigned j=(i+1)%3;
            if(!sea[i])polygon[count++]=v[i];
            if(sea[i]==sea[j])continue;
            Point dry=sea[i]?v[j].p:v[i].p,wet=sea[i]?v[i].p:v[j].p;
            for(int k=0;k<12;++k){
                const auto mid=(dry+wet)*.5;
                if(island.ocean(mid))wet=mid;else dry=mid;
            }
            edge[crossings]=land((dry+wet)*.5);
            polygon[count++]=edge[crossings++];
        }
        for(unsigned i=2;i<count;++i)tri(polygon[0],polygon[i-1],polygon[i]);
        if(crossings==2){
            const auto a=edge[0],b=edge[1];
            const auto exposure=[](Corner c){
                return std::clamp((23500.-adv::distance(c.p,adv::falls_channel))/10500.,0.,1.)*
                       std::clamp((-c.y-500.)/1600.,0.,1.);
            };
            const double rock_a=exposure(a),rock_b=exposure(b);
            if(rock_a>0. || rock_b>0.){
                // Exposed strata wrap the headland on either side of the water.
                const auto layer=[](Corner c,double t,unsigned color){return Corner{c.p,std::lerp(c.y,535.,t),color};};
                constexpr unsigned stone[]{0xb68765,0x966f58,0xb39271,0x826b5d,0x71675d};
                for(int i=0;i<5;++i){
                    const auto ca=mix(0xb69c78,stone[i],rock_a),cb=mix(0xb69c78,stone[i],rock_b);
                    quad(layer(a,i*.2,ca),layer(b,i*.2,cb),layer(b,(i+1)*.2,cb),layer(a,(i+1)*.2,ca),0);
                }
            }else quad(a,b,{b.p,535},{a.p,535},0xb69c78);
        }
    }
    static std::vector<double> terrain_axis(double center,std::array<double,2> quay_edges) {
        std::vector<double> axis;
        const double anchor=std::floor(center/12800.)*12800.;
        for(int offset=-230400;offset<=230400;offset+=800){
            const int step=std::abs(offset)<=38400?800:std::abs(offset)<=51200?1600:std::abs(offset)<=115200?3200:6400;
            if(offset%step==0)axis.push_back(anchor+offset);
        }
        // Exact quay corners keep the narrow channel open even between grid lines.
        const double first=axis.front(),last=axis.back();
        for(auto edge:quay_edges)if(edge>first && edge<last)axis.push_back(edge);
        std::ranges::sort(axis);
        axis.erase(std::unique(axis.begin(),axis.end()),axis.end());
        return axis;
    }
    void terrain() {
        const auto xs=terrain_axis(origin.x,{adv::river_west,adv::river_east}),zs=terrain_axis(origin.z,{adv::river_south,adv::river_north});
        const Point sw{xs.front(),zs.front()},ne{xs.back(),zs.back()};

        // A native venue can put the mesh origin kilometres from the car.
        // Keep detail along the actual roads even in coarse terrain tiles.
        const auto stride=xs.size()+1;
        std::vector<bool> fine(stride*(zs.size()+1)),native_x(xs.size()),native_z(zs.size());
        const auto mark_strip=[&](Point a,Point b,double margin,bool native){
            const auto range=[&](const auto& axis,double u,double v){
                auto first=std::upper_bound(axis.begin(),axis.end(),std::min(u,v)-margin);
                auto last=std::upper_bound(axis.begin(),axis.end(),std::max(u,v)+margin);
                if(last!=axis.end())++last;
                return std::pair{first-axis.begin(),last-axis.begin()};
            };
            const auto [x0,x1]=range(xs,a.x,b.x);
            const auto [z0,z1]=range(zs,a.z,b.z);
            for(auto z=z0;z<z1;++z)for(auto x=x0;x<x1;++x)fine[z*stride+x]=true;
            if(native){
                std::fill(native_x.begin()+x0,native_x.begin()+x1,true);
                std::fill(native_z.begin()+z0,native_z.begin()+z1,true);
            }
        };
        for(auto i:segments){
            const auto& s=island.roads[i];
            if(s.venue<0 && s.road!=adv::bridge && visible((s.a+s.b)*.5,120000.))
                mark_strip(s.a,s.b,s.width+1100.,false);
        }
        // The AI path can run well inside a bank. Follow the actual rails to
        // resolve the steep island grade under both sides of the track.
        for(const auto& course:island.circuits){
            if(course.clearance(origin)>45000.)continue;
            for(const auto& wall:course.walls){
                const auto a=course.origin+Point{double(wall.a.x),double(wall.a.z)};
                const auto b=course.origin+Point{double(wall.b.x),double(wall.b.z)};
                mark_strip(a,b,1400.,true);
            }
        }
        struct Sample {Corner v;bool sea;};
        const auto sample=[&](Point p){
            const bool sea=island.ocean(p);
            return Sample{sea?Corner{p,525}:land(p),sea};
        };
        const auto face=[&](Sample a,Sample b,Sample c){
            if(!(a.sea || b.sea || c.sea)){tri(a.v,b.v,c.v);return;}
            if(island.tunnel_cut((a.v.p+b.v.p+c.v.p)*(1./3.))<180.)
                tri({a.v.p,525},{b.v.p,525},{c.v.p,525},0x448f9c);
            if(!(a.sea && b.sea && c.sea))coastal_triangle({a.v,b.v,c.v},{a.sea,b.sea,c.sea});
        };
        // Share edge sample counts between fine cells and their stitched neighbours.
        const auto steps=[](double length,bool native){return int(std::ceil(length/(native?100.:200.)));};
        std::vector<Sample> prev(xs.size()),row(xs.size());
        std::vector<Sample> strip;
        for(std::size_t z=0;z<zs.size();++z){
            for(std::size_t x=0;x<xs.size();++x){
                row[x]=sample({xs[x],zs[z]});
                if(!z || !x)continue;
                const auto &a=prev[x-1],&b=prev[x],&c=row[x],&d=row[x-1];
                if(xs[x-1]>=adv::river_west && xs[x]<=adv::river_east && zs[z-1]>=adv::river_south && zs[z]<=adv::river_north)continue;
                const auto k=z*stride+x;
                const auto nx=steps(xs[x]-xs[x-1],native_x[x]),nz=steps(zs[z]-zs[z-1],native_z[z]);
                if(fine[k]){
                    strip.resize(nx+1);
                    for(int j=0;j<=nz;++j){
                        Sample above{};
                        for(int i=0;i<=nx;++i){
                            const auto q=sample({std::lerp(xs[x-1],xs[x],double(i)/nx),std::lerp(zs[z-1],zs[z],double(j)/nz)});
                            if(i && j){face(above,strip[i],q);face(above,q,strip[i-1]);}
                            above=strip[i];strip[i]=q;
                        }
                    }
                }else if(fine[k-stride] || fine[k+1] || fine[k+stride] || fine[k-1]){
                    // Stitch the coarse neighbour to every vertex on a fine edge.
                    const auto center=sample((a.v.p+c.v.p)*.5);
                    const auto fan=[&](Sample from,Sample to,int count){
                        auto last=from;
                        for(int i=1;i<count;++i){
                            const auto next=sample(from.v.p+(to.v.p-from.v.p)*(double(i)/count));
                            face(center,last,next);last=next;
                        }
                        face(center,last,to);
                    };
                    fan(a,b,fine[k-stride]?nx:1);fan(b,c,fine[k+1]?nz:1);
                    fan(c,d,fine[k+stride]?nx:1);fan(d,a,fine[k-1]?nz:1);
                }else{
                    face(a,b,c);face(a,c,d);
                }
            }
            prev.swap(row);
        }
        if(sw.x<adv::river_east && ne.x>adv::river_west && sw.z<adv::river_north && ne.z>adv::river_south){
            const std::array<Point,4> bank{{{adv::river_west,adv::river_south},{adv::river_east,adv::river_south},
                {adv::river_east,adv::river_north},{adv::river_west,adv::river_north}}};
            quad({bank[0],140},{bank[1],140},{bank[2],140},{bank[3],140},0x397f89);
            for(unsigned i=0;i<4;++i){
                const auto a=bank[i],b=bank[(i+1)%4];
                for(int j=0;j<40;++j){
                    const auto from=a+(b-a)*(j/40.),to=a+(b-a)*((j+1)/40.);
                    quad(land(from),land(to),{to,150},{from,150},0x846e56);
                }
            }
        }
    }
    // Start at the actual outer pavement vertices, including their shared
    // miters. The toe overlaps the terrain slightly to cover grid interpolation.
    void roadside(Corner a,Corner b,Point out_a,Point out_b,adv::Road road){
        const auto profile=[&](Corner rim,Point outward){
            const auto bank=adv::road_bank(rim.p,road);
            const auto gravel=rim.p+outward*bank.shoulder;
            const double fill=bank.fill(bank.shoulder);
            auto toe=land(rim.p+outward*bank.reach);
            toe.y+=3.;
            const auto stone=mix(toe.color,0xa2957c,.55);
            rim.color=stone;
            const Corner shoulder{gravel,island.land_height(gravel)-fill,stone};
            return std::array{rim,shoulder,toe};
        };
        const auto x=profile(a,out_a),y=profile(b,out_b);
        quad(x[0],x[1],y[1],y[0],0);
        auto u=x[1],v=y[1];
        u.color=mix(x[2].color,0x796041,.32);
        v.color=mix(y[2].color,0x796041,.32);
        quad(u,x[2],y[2],v,0);
        // Roll the last few centimetres into the hillside instead of leaving
        // a vertical lip where the terrain dips between samples.
        auto left=x[2],right=y[2];
        left.p=left.p+out_a*140.;right.p=right.p+out_b*140.;
        left.y=island.land_height(left.p)+90.;right.y=island.land_height(right.p)+90.;
        quad(x[2],left,right,y[2],0);
    }
    unsigned pavement_color(const adv::Segment& s) const {
        const bool dirt=s.road==adv::logging || s.road==adv::quarry_cut;
        const auto climate=island.biome_weights((s.a+s.b)*.5);
        unsigned asphalt=mix(0x59636a,0x8e7561,climate[adv::ember]*.85);
        asphalt=mix(asphalt,0x57545a,climate[adv::ember]*basalt_fraction((s.a+s.b)*.5));
        asphalt=mix(asphalt,0x76848c,climate[adv::whitecap]);
        asphalt=mix(asphalt,0x464e57,climate[adv::kasumi]);
        if(dirt)asphalt=mix(asphalt,0x957958,.35+.65*climate[adv::kings_wood]);
        return asphalt;
    }
    using Section=std::array<Corner,8>;
    Section section(const adv::Segment& s,double along,double lowered) const {
        const auto v=s.b-s.a;
        const double len=adv::distance(s.a,s.b);
        const bool dirt=s.road==adv::logging || s.road==adv::quarry_cut;
        const double w=s.width,verge=dirt?80:60;
        const std::array<double,8> offsets{-w,-w+verge,-w+verge+14,-9,9,w-verge-14,w-verge,w};
        const double t=along/len;
        const auto center=along==len?s.b:s.a+v*t;
        const auto side=along==len?s.side_b:s.side_a+(s.side_b-s.side_a)*t;
        std::array<Corner,8> row;
        for(unsigned j=0;j<row.size();++j){
            const auto p=center+side*(offsets[j]*s.half_width(t)/w);
            double y=island.deck(p,s.road,lowered)-std::lerp(s.lift_a,s.lift_b,t)-2.-.35*unsigned(s.road);
            if(s.road==adv::access_road)if(const auto c=island.venue_at(p,2000))
                if(const auto native=c->pavement(p,y);native && std::abs(y-native->y)<200)y=native->y+12.;
            row[j]={p,y};
        }
        return row;
    }
    void roads(bool drawbridge,double lowered) {
        for(const auto i:segments){
            const auto& s=island.roads[i];
            if(s.venue>=0)continue;
            const bool leaf=s.road==adv::bridge && s.a.z==adv::river_south && s.b.z==adv::river_north;
            if(leaf!=drawbridge || !visible((s.a+s.b)*.5,119000))continue;
            if(leaf){
                for(int bank:{-1,1}){
                    const double hinge=bank<0?adv::river_south:adv::river_north;
                    const double angle=adv::leaf_angle(lowered),half=adv::leaf_length;
                    const double tip=hinge-bank*half*std::cos(angle),y=-30.-half*std::sin(angle);
                    for(int j=0;j<8;++j){
                        const double x=-s.width+j*s.width/4.,end=x+s.width/4.;
                        pave({{x,hinge},-30},{{end,hinge},-30},{{end,tip},y},{{x,tip},y},j==0 || j==7?0xc2ae76:0x70858a);
                        quad({{x,tip},y},{{end,tip},y},{{end,tip},y+38},{{x,tip},y+38},j%2?0x403f38:0xeac254);
                    }
                    for(int edge:{-1,1}){
                        const double x=edge*(s.width-20);
                        quad({{x,hinge},-35},{{x,tip},y-5},{{x,tip},y-99},{{x,hinge},-129},0xb65a43);
                        box({x,hinge+bank*120},-32,32,28,186,0x54696d,lowered==1.?0x71df9b:0xe6523e);
                    }
                }
                continue;
            }
            const auto v=s.b-s.a;
            const double len=adv::distance(s.a,s.b);
            const bool dirt=s.road==adv::logging || s.road==adv::quarry_cut;
            const unsigned asphalt=pavement_color(s);
            const double finish=len-s.trim_b;
            auto previous=section(s,s.trim_a,lowered);
            for(double start=s.trim_a;start<finish;){
                // Split at paint transitions, with the phase measured along the entire road.
                const double phase=std::fmod(s.chainage+start+.00001,1160.);
                const bool dash=phase<360;
                const double end=std::min({finish,start+480.,start+(dash?360.:1160.)-phase+.00001});
                const auto next=section(s,end,lowered);
                const auto mid=s.a+v*((start+end)/(2.*len));
                const bool junction=island.nearest_site(mid,1500).has_value() ||
                    adv::distance(mid,island.gates[adv::downhill].front())<1600;
                const unsigned shoulder=dirt?0xbba378:0x9e9a80;
                const unsigned edge=dirt?shoulder:0xe9ddb6;
                const unsigned center=dash && !dirt?0xedc672:asphalt;
                const std::array<unsigned,7> colors{shoulder,edge,asphalt,center,asphalt,edge,shoulder};
                for(unsigned j=0;j<colors.size();++j){
                    const auto first=vertices.size();
                    pave(previous[j],previous[j+1],next[j+1],next[j],junction?asphalt:colors[j]);
                    if(!dirt && !junction && (j==1 || j==5 || (j==3 && dash)))
                        finish_from(first,SurfaceFinish::road_paint);
                }
                if((s.road==adv::circuit_road || s.road==adv::access_road) && std::max(s.lift_a,s.lift_b)>40){
                    // Give raised carriageways a continuous face. Leave clearance below high decks.
                    const double lift=std::lerp(s.lift_a,s.lift_b,(start+end)/(2.*len));
                    const double depth=lift>380?100.:lift+55.;
                    for(unsigned edge:{0u,7u}){
                        const auto a=previous[edge],b=next[edge];
                        quad(a,b,{b.p,b.y+depth},{a.p,a.y+depth},lift>380?0x727978:0x9b896c);
                    }
                    if(lift>380 && std::floor((s.chainage+start)/2400.)!=std::floor((s.chainage+end)/2400.)){
                        const auto base=island.ground(mid);
                        const double h=base-island.deck(mid,s,1)-90.;
                        if(h>0)box(mid,base+12,95,85,h+12,0x89918a,0x89918a);
                    }
                }
                const bool crossing=s.road==adv::viaduct || island.ocean(mid) ||
                    (s.road==adv::highway && !adv::road_bank(mid,s.road).rise);
                if(crossing || s.road==adv::tunnel){
                    for(unsigned edge:{0u,7u}){
                        const auto a=previous[edge],b=next[edge];
                        const double h=s.road==adv::tunnel?840.:105.;
                        contacts_.wall(a.p,b.p,a.y+150,b.y+150,h+150);
                        quad(a,b,{b.p,b.y-h},{a.p,a.y-h},s.road==adv::tunnel?0x596268:0xaaa38f);
                        quad(a,b,{b.p,b.y+150},{a.p,a.y+150},0x736e62);
                    }
                    if(s.road==adv::tunnel){
                        // Faceted arch follows the cutting. The high center leaves clearance
                        // for the chase camera and the ribs make movement legible inside.
                        const auto arch=[](const auto& row,double t){
                            const auto a=row.front(),b=row.back();
                            return Corner{a.p+(b.p-a.p)*t,std::lerp(a.y,b.y,t)-840.-420.*std::sin(t*3.14159265)};
                        };
                        const bool rib=std::fmod(s.chainage+start,1800.)<350.;
                        for(int f=0;f<4;++f)
                            quad(arch(previous,f*.25),arch(previous,(f+1)*.25),arch(next,(f+1)*.25),arch(next,f*.25),
                                rib?0x929187:0x626e72);
                        for(unsigned edge:{0u,7u}){
                            const auto a=previous[edge],b=next[edge];
                            const double side=edge?1.:-1.;
                            const auto outer_a=a.p+s.side_a*(side*2600.),outer_b=b.p+s.side_b*(side*2600.);
                            quad({a.p,a.y-840},{b.p,b.y-840},land(outer_b),land(outer_a),0x7d8170);
                        }
                        if(std::floor((s.chainage+start)/1750)!=std::floor((s.chainage+end)/1750)){
                            lamp(previous[1].p,previous[1].y-620);
                        }
                    }else if(std::floor((s.chainage+start)/3200)!=std::floor((s.chainage+end)/3200)){
                        const double floor=island.ground(mid);
                        const double h=floor-island.deck(mid,s,1);
                        if(h>160)box(mid,floor+20,130,130,h-54,0x8a8276,0xb8ab96);
                    }
                }else{
                    const auto side=[&](double t){return s.side_a+(s.side_b-s.side_a)*t;};
                    const auto a=side(start/len),b=side(end/len);
                    roadside(previous.back(),next.back(),a,b,s.road);
                    roadside(next.front(),previous.front(),b*-1.,a*-1.,s.road);
                }
                start=end;previous=next;
            }
            // Keep the mountain and forest routes dark between settlements.
            if(!s.trim_a && i%2==0 && s.road!=adv::tunnel && s.road!=adv::logging &&
               (s.road==adv::quay || island.biome_weights(s.a)[adv::kasumi]>.38 ||
                adv::distance(s.a,adv::harbor_start)<23000 || island.nearest_site(s.a,7200))){
                const auto verge=s.a+s.side_a*(s.half_width(0)+210.);
                const auto y=island.ground(verge);
                const auto head=verge-s.side_a*305.;
                if(!island.water(verge) && island.road_clearance(verge)>100.){
                    box(verge,y+35,16,16,755,0x566169,0x97aaa8,false);
                    stalk({verge,y-668},{head,y-745},16,0x566169);
                    box(head,y-724,46,61,34,0x556267,0x97aaa8,false);
                    lamp(head,y-713);
                }
            }
            if(!drawbridge && !s.trim_a && i%3==0){
                const Point post=s.a+s.side_a*(s.half_width(0)+70);
                // A road can start exactly in front of a garage. Keep its entrance clear.
                const bool driveway=std::ranges::any_of(adv::homes,[&](const auto& home){
                    const auto d=post-home.bay();
                    const double z=d.z*home.facing();
                    return std::abs(d.x)<620 && z>-650 && z<std::abs(home.approach)+160;
                });
                if(!driveway && !island.water(post))road_marker(post,false);
            }
        }
    }
    static unsigned hash(int x,int z) {
        unsigned n=unsigned(x)*0x9e3779b9u ^ unsigned(z)*0x85ebca6bu;
        n=(n^(n>>16))*0x7feb352du;
        return n^(n>>15);
    }
    void crown(Point p,double base,double w,double h,unsigned seed,unsigned color,bool rock) {
        // Three irregular rings give deciduous crowns and exposed rock different silhouettes.
        constexpr int sides=7;
        std::array<Corner,sides> foot,belly,rim;
        for(int i=0;i<sides;++i){
            const auto variation=hash(i,int(seed));
            const double a=(i+(seed%19)*.064)*6.28318530718/sides;
            const Point edge{std::cos(a)*w*(.82+(variation%39)*.01),std::sin(a)*w*(rock?.70:.92)};
            foot[i]={p+edge*(rock?1.:.62),rock?base+w*.42:base};
            belly[i]={p+edge,base-h*(rock?.27:.36)};
            rim[i]={p+edge*.62+Point{w*.11,0},base-h*(.75+(variation%16)*.01)};
        }
        for(int i=0;i<sides;++i){
            const int j=(i+1)%sides;
            if(rock && h>110.)contacts_.wall(foot[i].p,foot[j].p,base,base,h*.8);
            quad(foot[i],foot[j],belly[j],belly[i],mix(color,0x443d35,.28));
            quad(belly[i],belly[j],rim[j],rim[i],mix(color,rock?0xdaaf87:0x9cab64,(i%3)*.10));
            tri(rim[i],rim[j],{p+Point{w*.12,0},base-h},mix(color,rock?0xedcc9a:0xaaae69,.25));
        }
    }
    void marker_mesh(Point p,double base,bool stone){
        if(stone){
            box(p,base,58,58,180,0x999384,0xc0ad8e,false);
            box(p,base-180,65,65,42,0xd4b477,0xf5cc81,false);
        }else box(p,base,16,16,100,0xeee0bf,0xe29b52,false);
    }
    void road_marker(Point p,bool stone){
        const auto first=vertices.size();
        const double base=island.ground(p)+(stone?0:10),height=stone?222.:100.;
        marker_mesh(p,base,stone);
        trees.emplace(adv::tree_key(p),Tree{p,base,height,0,false,first,vertices.size()-first,stone?Tree::stone:Tree::post});
        contacts_.tree({p,base,stone?58.:16.,height,true});
    }
    void tree(Point p,double y,double h,unsigned seed,bool pine) {
        const auto first=vertices.size();
        tree_mesh(p,y,h,seed,pine);
        trees.emplace(adv::tree_key(p),Tree{p,y,h,seed,pine,first,vertices.size()-first});
        contacts_.tree({p,y,h*.043,h*.63});
    }
    void tree_mesh(Point p,double y,double h,unsigned seed,bool pine){
        box(p,y+52,h*.043,h*.043,h*.63,0x68513b,0x8c704a,false);
        if(pine){
            const unsigned foliage=seed&1?0x3c6956:0x48745b;
            cone(p,y-h*.20,h*.31,h*.61,foliage);
            cone(p,y-h*.48,h*.24,h*.56,mix(foliage,0x84945e,.24));
        }else crown(p,y-h*.34,h*.40,h*.70,seed,seed&1?0x6d8c50:0x829154,false);
    }
    void fallen_trees(const adv::Drive& drive){
        for(const auto& [key,fall]:drive.fallen()){
            const auto it=trees.find(key);
            if(it==trees.end())continue;
            const auto& t=it->second;
            const auto first=vertices.size();
            if(t.kind!=Tree::tree)marker_mesh(t.p,t.base,t.kind==Tree::stone);
            else tree_mesh(t.p,t.base,t.height,t.seed,t.pine);
            // Rotate the intact trunk and canopy about their root, settling
            // the crown on the local slope. World Y points down.
            const double phase=std::min(1.,(drive.ticks()-fall.tick+1)/double(adv::hz/2));
            const auto dir=fall.direction;
            const auto tip=t.p+dir*(t.height*.72);
            const double slope=t.kind==Tree::tree?island.land_height(tip)-t.base:island.ground(tip)-island.ground(t.p);
            const double angle=(1.32+std::atan2(slope,t.height*.72))*phase*phase;
            const auto root=t.p-origin;
            const auto c=std::cos(angle),s=std::sin(angle);
            for(auto& v:std::span(vertices).subspan(first)){
                const double h=v.y-(datum-t.base)/island_render_radius;
                const double d=(v.x-root.x/island_render_radius)*dir.x+(v.z-root.z/island_render_radius)*dir.z;
                const double shift=h*s+d*(c-1.);
                v.x+=float(shift*dir.x);v.z+=float(shift*dir.z);v.y+=float(h*(c-1.)-d*s);
            }
        }
    }
    // Faceted, rounded silhouettes match the original course models.
    void round_prop(Point p,double y,double radius,double height,unsigned color) {
        const auto vertex=[&](int side,int band){
            const double a=side*.78539816,b=(band-2)*.78539816;
            return Corner{p+Point{std::cos(a),std::sin(a)}*(radius*std::cos(b)),y-height*std::sin(b)};
        };
        for(int i=0;i<8;++i)for(int j=0;j<4;++j)
            quad(vertex(i,j),vertex(i+1,j),vertex(i+1,j+1),vertex(i,j+1),
                 mix(color,0x40505b,.07*(3-j)+.026*std::abs(i-3)));
    }
    void stalk(Corner a,Corner b,double radius,unsigned color) {
        const auto d=b.p-a.p;const double run=std::hypot(d.x,d.z),rise=a.y-b.y;
        const double len=std::hypot(run,rise);
        const Point along=run?d*(1/run):Point{1,0},side{-along.z,along.x};
        const auto ring=[&](Corner c,int i){
            const double u=std::cos(i*1.04719755)*radius,v=std::sin(i*1.04719755)*radius;
            return Corner{c.p+side*u+along*(v*rise/len),c.y+v*run/len};
        };
        for(int i=0;i<6;++i){
            quad(ring(a,i),ring(a,i+1),ring(b,i+1),ring(b,i),mix(color,0x304647,.06*std::abs(3-i)));
            tri(ring(b,i),ring(b,i+1),b,color);
        }
    }
    void snowman(Point p,Point facing) {
        const double y=island.land_height(p);
        const Point side{-facing.z,facing.x};
        round_prop(p,y-73,106,108,0xe6eee9);
        round_prop(p,y-204,79,80,0xf5f2e7);
        round_prop(p,y-308,58,56,0xfffae7);
        stalk({p,y-261},{p,y-279},62,0xbb4336);
        stalk({p+facing*58,y-268},{p+facing*82+side*13,y-208},14,0xd94737);
        stalk({p,y-351},{p,y-361},74,0x333e49);
        stalk({p,y-359},{p,y-405},46,0x344653);
        stalk({p+facing*52,y-302},{p+facing*90,y-297},10,0xf29131);
        for(int sign:{-1,1}){
            round_prop(p+facing*51+side*(sign*20.),y-320,8,8,0x283740);
            stalk({p+side*(sign*63.),y-212},{p+side*(sign*141.),y-260},8,0x69513d);
        }
        for(int i=0;i<2;++i)round_prop(p+facing*(i?76.:71.),y-185-i*46.,8,8,0x35414a);
    }
    void cactus(Point p,double size,unsigned seed) {
        const auto y=island.land_height(p);const double angle=(seed%61)*.103;
        const Point side{std::cos(angle),std::sin(angle)};
        const auto at=[&](double x,double h){return Corner{p+side*(size*x),y-size*h};};
        const unsigned green=seed&1?0x598b66:0x749461;
        stalk(at(0,-.08),at(0,.94),size*.105,green);
        round_prop(p,y-size*.94,size*.106,size*.11,green);
        for(int sign:{-1,1}){
            const double h=sign>0?.48:.29;
            stalk(at(.055*sign,h),at(.235*sign,h+.06),size*.068,green);
            stalk(at(.235*sign,h+.06),at(.26*sign,h+.28),size*.071,green);
            round_prop(at(.26*sign,h+.28).p,at(0,h+.28).y,size*.072,size*.078,green);
        }
    }
    void building(Point p,double w,double l,double h,unsigned walls,unsigned roof) {
        const double y=island.land_height(p);
        double foot=y+35;
        for(int x:{-1,1})for(int z:{-1,1})foot=std::max(foot,island.land_height(p+Point{x*w,z*l})+35.);
        box(p,foot,w,l,foot-y+h,walls,walls);
        const double eave=y-h,ridge=eave-w*.48;
        for(int sign:{-1,1}){
            const Point a=p+Point{sign*(w+45),-l-40},b=a+Point{0,2*l+80};
            quad({a,eave},{b,eave},{p+Point{0,l+40},ridge},{p+Point{0,-l-40},ridge},sign<0?roof:mix(roof,0xefe1ba,.20));
            const auto g=p+Point{0,sign*l};
            tri({g+Point{-w,0},eave},{g+Point{w,0},eave},{g,ridge},walls);
            box(g+Point{0,sign*4.},y,w*.39,8,h*.68,0x535f5b,0x877d66);
            box(p+Point{sign*(w+3),-l*.35},y-h*.40,6,l*.20,h*.32,0x52686c,0x899b91,false,SurfaceFinish::window_light);
        }
    }
    void sailboat(Point p,bool red) {
        constexpr double sea=525;
        const Point bow=p+Point{0,365},port=p+Point{-112,-175},starboard=p+Point{112,-175};
        for(const auto side:{port,starboard})
            quad({bow,sea-82},{side,sea-75},{side,sea+15},{bow,sea+10},0x855e46);
        tri({bow,sea-82},{port,sea-75},{starboard,sea-75},0xceaa7c);
        box(p,sea-75,8,8,690,0x755d4b,0xbe9d73);
        tri({p+Point{0,-18},sea-715},{p+Point{0,-20},sea-163},{p+Point{110,-258},sea-193},red?0xc66c4e:0xe9cd84);
        tri({p+Point{0,20},sea-627},{p+Point{0,35},sea-199},{p+Point{-68,302},sea-145},0xf3e4bc);
    }
    void basalt_column(Point p,double r,double h,unsigned seed) {
        const double y=island.land_height(p);
        const double angle=(seed%17)*.061;
        const auto side=[&](int i){
            const auto a=angle+i*1.04719755;
            return Point{std::cos(a)*r,std::sin(a)*r};
        };
        const unsigned rock=mix(0x433f46,0x88604d,(seed%11)*.062);
        const auto lean=side(2)*.34;
        for(int i=0;i<6;++i){
            const auto a=side(i),b=side(i+1);
            contacts_.wall(p+a*1.25,p+b*1.25,y+r,y+r,h+r);
            const auto cap=[&](Point edge){return Corner{p+lean+edge*.77,y-h+edge.x*.32};};
            const auto shade=mix(rock,0xa49281,.15+.14*std::cos(angle+i*1.04719755));
            quad({p+a*1.25,y+r},{p+b*1.25,y+r},cap(b),cap(a),shade);
            tri(cap(a),cap(b),{p+lean,y-h},mix(rock,0xb5a395,.39));
        }
    }
    void ember_verge(const adv::Segment& road,double strength) {
        const double basalt=basalt_fraction(road.a);
        const auto seed=hash(int(road.a.x),int(road.a.z));
        const Point along{-road.side_a.z,road.side_a.x};
        for(int sign:{-1,1}){
            const auto n=hash(int(seed),sign);
            if((n%1024)/1024.>strength*(.28+.62*basalt))continue;
            const auto outward=road.side_a*sign;
            const auto foot=road.a+outward*(road.width+410+n%610);
            const auto color=mix(0xbf8052,0x51494a,basalt);
            // Loose scree at the cut gives way to jointed rock behind it.
            for(int j=0;j<3;++j){
                const unsigned k=hash(int(n),j);
                const auto rock=foot+along*(j*340.-340.)+outward*(k%350);
                const double r=95+k%190;
                if(!island.water(rock) && island.road_clearance(rock)>r*1.4)
                    crown(rock,island.land_height(rock)+r*.30,r,r*(.7+(k%11)*.08),k,color,true);
            }
            if((n>>12)%100>=18+basalt*48)continue;
            const auto ledge=foot+outward*(1400+(n>>8)%2500);
            const double h=1050+(n>>4)%1700+basalt*2300;
            if(island.shore_distance(ledge)<4000 || island.road_clearance(ledge)<1650)continue;
            if((n>>20)%100>basalt*94){
                crown(ledge,island.land_height(ledge)+460,1250,h*.72,n,color,true);
                continue;
            }
            crown(ledge,island.land_height(ledge)+280,1310,h*.42,n,color,true);
            for(int j=-2;j<=2;++j){
                const auto k=hash(int(n),j+19);
                const auto p=ledge+along*(j*630.)+outward*(k%480);
                if(island.water(p) || island.road_clearance(p)<850)continue;
                basalt_column(p,380+k%210,h*(.65-.16*std::abs(j)+.012*(k%22)),k);
            }
        }
    }
    void countryside() {
        constexpr int cell=5800,radius=13;
        const int cx=int(std::floor(origin.x/cell)),cz=int(std::floor(origin.z/cell));
        for(int z=cz-radius;z<=cz+radius;++z)for(int x=cx-radius;x<=cx+radius;++x){
            const auto seed=hash(x,z);
            const Point center{(x+.5)*cell,(z+.5)*cell};
            if(!visible(center,73500))continue;
            const auto* venue=island.venue_at(center,19500.);
            const auto distribution=island.biome_weights(center);
            const auto basalt=basalt_fraction(center);
            const unsigned count=3+unsigned(distribution[adv::kings_wood]*12+distribution[adv::mirror_lake]*5+
                distribution[adv::ember]*(1.+3.*basalt))+seed%4;
            for(unsigned k=0;k<count;++k){
                const auto n=hash(int(seed),int(k));
                const Point p=center+Point{double(int(n&4095)-2048),double(int((n>>12)&4095)-2048)};
                if(venue){
                    const double density=std::clamp((venue->clearance(p)-6500.)/11000.,0.,1.);
                    if(double(n%1024)/1024.>=density)continue;
                }
                if((std::abs(p.x)<12500 && std::abs(p.z-7100)<10000) || island.water(p))continue;
                if(adv::distance(p,adv::cinder_vent)<21500 || adv::distance(p,adv::falls_channel)<7200)continue;
                if(std::ranges::any_of(island.arenas,[&](const auto& a){return adv::distance(p,a.center)<26500;}))continue;
                if(std::ranges::any_of(adv::pickups,[&](const auto& item){
                    const auto d=p-item.p;
                    return item.kind==adv::Find::ring?std::abs(d.x)<1600 && d.z>-8500 && d.z<3500:adv::distance(p,item.p)<1100;
                }))continue;
                const double clear=island.road_clearance(p);
                if(clear<1150 || island.nearest_site(p,3200))continue;
                if(in_rival_path(p) || activity_clearing(p))continue;
                if(std::ranges::any_of(adv::homes,[&](const auto& home){return adv::distance(p,home.bay())<3800;}))continue;
                if(std::ranges::any_of(adv::vendors,[&](const auto& shop){
                    const auto d=p-shop.bay;
                    return std::abs(d.x)<5200 && std::abs(d.z)<(shop.type==adv::Dealer::airport?18000:3800);
                }))continue;
                if(const auto site=island.nearest_site(p,15000);site && *site>=adv::harbor_view){
                    const auto from=island.sites[*site],delta=p-from,view=adv::sightlines[*site-adv::harbor_view]-from;
                    if(delta.x*view.x+delta.z*view.z>.6*adv::distance(from,p)*std::hypot(view.x,view.z))continue;
                }
                const double y=island.land_height(p);
                double total=0;for(auto chance:distribution)total+=chance;
                double sample=total*(hash(int(n),31)%65536)/65536.;
                unsigned biome=0;
                while(biome+1<adv::region_count && (sample-=distribution[biome])>0)++biome;
                if(biome==adv::whitecap){
                    if(-y<10500 && n%4)tree(p,y,600+n%970,n,true);
                    else crown(p,y+160,350+n%720,410+n%680,n,n%3?0xaaaeb0:0xe9ebe2,true);
                }else if(biome==adv::ember){
                    const auto stone=mix(n&1?0xb87652:0xce9660,n&1?0x574c4e:0x70605d,basalt);
                    if(island.shore_distance(p)<2300){
                        if(n%4==0)tree(p,y,580+n%660,n,false);
                        else for(int j=0;j<5;++j)cone(p+Point{j*67.,double((n>>j)%170)},y+20,52,160+(n>>j)%200,0x839455);
                    }else if(n%9==0 && (n>>10)%100>basalt*86)cactus(p,320+n%300,n);
                    else if(n%4 || (n>>8)%100<basalt*100)
                        crown(p,y+160,230+n%810,250+n%890+basalt*(n%1350),n,stone,true);
                    else crown(p,y+28,220+n%320,160+n%220,n,0x90905d,false);
                }else if(biome==adv::mirror_lake && island.shore_distance(p)<6000){
                    for(int t=0;t<4;++t)cone(p+Point{t*80.,double(t%2)*120},y,38,190+(n%140),0x92a063);
                }else if(biome==adv::lower_vale && n%4){
                    // Orchard rows and hedges leave open views across the valley floor.
                    if(k==0)for(int t=-2;t<=2;++t){
                        const auto q=p+Point{t*400.,0};
                        if(island.road_clearance(q)>460 && !island.water(q))tree(q,island.land_height(q),520,n,false);
                    }
                }else if(biome==adv::kasumi && k<3 && clear<12500){
                    if(distribution[adv::kasumi]<.55){
                        if(k==0)building(p,310,465,410,0xb7af97,0x846e62);
                        continue;
                    }
                    const double h=760+(n%3950)*distribution[adv::kasumi];
                    box(p,y+160,490+n%230,585,h+160,0x899391,0xc0ad9c);
                    for(double deck=450;deck<h;deck+=680)box(p,y-deck,495+n%230,590,160,0x526c75,0xa9aea2,true,SurfaceFinish::window_light);
                    if(n%3==0)box(p,y-h,180,255,190,0x748688,0xb7bdad);
                }else if(biome!=adv::kasumi || n%4==0){
                    tree(p,y,650+n%(biome==adv::kings_wood?1500:820),n,biome==adv::kings_wood || (biome==adv::mirror_lake && n%3==0));
                }
            }
        }
        // Small settlements, timber stacks and cut faces follow the roads, on alternating verges.
        for(auto i:segments){
            const auto& s=island.roads[i];
            if(i%11==0 && visible(s.a) && island.shore_distance(s.a)<18000){
                const auto anchorage=s.a+s.side_a*(16000.+hash(int(i),1)%9500);
                if(island.ocean(anchorage))sailboat(anchorage,i%2==0);
            }
            if(s.venue>=0 || s.road==adv::bridge || !visible(s.a,74000) || island.venue_at(s.a,8000) || island.nearest_site(s.a,9500))continue;
            if(s.road==adv::parkway){
                const auto ember=island.biome_weights(s.a)[adv::ember];
                if(ember>0.)ember_verge(s,ember);
            }
            if(i%5)continue;
            const unsigned n=hash(int(i),17);
            const Point p=s.a+s.side_a*((n&1?1.:-1.)*(s.width+1300+n%1000));
            if(island.water(p) || in_rival_path(p) || activity_clearing(p) || island.road_clearance(p)<1300 ||
               std::ranges::any_of(adv::homes,[&](const auto& home){return adv::distance(p,home.bay())<4200;}))continue;
            const unsigned district=island.district(p);
            const double y=island.land_height(p);
            if(district==adv::ember){
                if(basalt_fraction(p)>.45 || island.shore_distance(p)<8500)continue;
                if(n%3==0)cactus(p,450+n%240,n);
                else if(n%4)crown(p,y+240,1200,1150+n%670,n,0xae7955,true);
                else{
                    // A loading hopper on steel legs, with a chute above the spoil pile.
                    for(int sign:{-1,1})box(p+Point{sign*250.,0},y+80,42,150,680,0x786b55,0xd4ac62);
                    box(p,y-525,340,235,240,0xba884d,0xe0b46a);
                    box(p+Point{440,0},y-480,390,68,72,0xcf9751,0xe7bd76);
                    crown(p+Point{845,0},y+100,500,450,n,0xad8065,true);
                }
            }
            else if(district==adv::kings_wood){
                for(int j=0;j<4;++j)box(p+Point{0,j*115.},y,480,52,105,0x8b6646,0xb18a5a);
                box(p+Point{0,165},y-100,480,100,95,0x906c45,0xbc9866);
            }else if(district==adv::kasumi){
                const double h=950+n%3000;
                box(p,y+100,500,630,h+100,0x839090,0xa49b90);
                for(double floor=450;floor<h;floor+=480)
                    box(p,y-floor,505,635,95,0x5c7077,0xb8b4a1,true,SurfaceFinish::window_light);
                box(p,y-h,180,210,150,0x798486,0xc4bda9);
            }else if(district==adv::whitecap){
                if(n%6==0)building(p,345,480,425,0x95745b,0xdbdad1);
                else if(n%4==0 && y<-8500)snowman(p,(s.a-p)*(1./adv::distance(s.a,p)));
            }else if(n%4){
                building(p,290+n%110,430+n%240,335,district==0?0xc2b494:0xe1d1ac,n%3?0x836454:0x667474);
                for(int j=0;j<4;++j){
                    const Point post=p+Point{-450.+j*275.,810};
                    const double ground=island.land_height(post);
                    box(post,ground+25,15,15,160,0xa38c65,0xcebb95);
                    if(j<3)box(post+Point{137,0},ground-64,138,9,37,0xad9878,0xc8b48e);
                }
            }
        }
    }
    void star(Point p,double y,unsigned tick) {
        const double spin=tick*.08;
        for(int i=0;i<10;++i){
            const auto tip=[&](int n){const double a=n*.62831853,r=n%2?145.:340.;
                return Corner{p+Point{std::cos(spin),std::sin(spin)}*(std::sin(a)*r),y-std::cos(a)*r};};
            tri({p,y},tip(i),tip(i+1),i%2?0xfd94c1:0xffc763);
        }
    }
    void arch(Point p,unsigned color) {
        const double y=island.ground(p);
        for(int sign:{-1,1})box(p+Point{sign*1060.,0},y,65,84,790,0xe6dbad,color);
        box(p,y-715,1140,96,150,color,0xf4db91);
    }
    void skill_gate(const adv::RoadChallenge& c,Point p,Point forward,bool middle=false){
        if(!visible(p,30000))return;
        const Point side{forward.z,-forward.x};
        const auto y=island.ground(p);
        if(c.kind==adv::ChallengeKind::flight){
            // Open pylons mark the horizontal course at every legal flying height.
            for(int sign:{-1,1}){
                const auto q=p+side*(sign*(middle?1500.:1200.));
                for(int j=0;j<12;++j)box(q,y-j*1100,53,53,660,j%2?0x42ebdb:0xffbc53,0xfffcdd,false);
            }
            return;
        }
        const auto camera=c.kind==adv::ChallengeKind::camera;
        const auto color=camera?0xffbe40:c.kind==adv::ChallengeKind::jump?0xff5ba4:
                         c.kind==adv::ChallengeKind::drift?0xaa81ff:0x42ebdb;
        // Slim reflective flags leave the driver's sightline open in both directions.
        for(int sign:{-1,1}){
            const double x=sign*(middle?1430.:c.kind==adv::ChallengeKind::jump?700.:1040.);
            const auto q=p+side*x;
            const auto at=[&](double dx,double h){return Corner{q+side*(sign*dx),y-h};};
            box(q,y+160,23,23,740,0x243844,color);
            if(camera){
                box(q,y-365,94,94,214,color,0x263645);
                for(int face:{-1,1})box(q+forward*(face*97.),y-425,45,45,99,0x1a2535,0x9fffff);
            }else{
                quad(at(0,200),at(175,305),at(175,575),at(0,575),color);
                quad(at(0,580),at(175,580),at(175,618),at(0,618),0xfff3d9);
            }
        }
    }
    void sprint_gate(adv::Event e,unsigned gate){
        const auto count=island.gates[e].size();
        const auto pose=[&]()->adv::TrackPose{
            if(adv::showcase(e)){
                const auto& run=adv::challenge(e);
                const auto p=gate?island.gates[e][gate-1]:run.start;
                const auto v=run.forward();
                return {p,island.ground(p),std::uint16_t(int(-std::atan2(v.x,v.z)*65536./6.28318530718))};
            }
            const auto& path=island.sprints[adv::sprint_index(e)];
            return island.on_sprint(e,path.length()*gate/count,0);
        }();
        const auto p=pose.p;
        if(!visible(p,72000))return;
        const double angle=pose.yaw*6.28318530718/65536.;
        const Point side{std::cos(angle),std::sin(angle)};
        const auto y=pose.y;
        const double lift=e==adv::jet_dash && gate?1600.:0.;
        const auto at=[&](double x,double h){return Corner{p+side*x,y-h-lift};};
        const auto color=gate==count?0xffbc53:gate?0x70d3b6:0xff8465;
        for(int sign:{-1,1})box(p+side*(sign*922.),y+160,40,40,992+lift,0x273744,color);
        quad(at(-965,675),at(965,675),at(965,830),at(-965,830),color);
        if(gate==count || !gate)for(int j=-10;j<10;++j)for(int k=0;k<2;++k){
            const auto q=[&](int x,int h){return Corner{p+side*(96.*x)+Point{side.z,-side.x}*6.,y-lift-685.-68*h};};
            quad(q(j,k),q(j+1,k),q(j+1,k+1),q(j,k+1),(j+k)%2?0x203641:0xfff1cc);
        }
    }
    void volcano() {
        const auto vent=adv::cinder_vent;
        if(!visible(vent,145000))return;
        // Two branching flows spill over the road-facing rim and cool into basalt.
        for(int branch:{-1,1}){
            const auto bed=[&](int i,double side){
                const double t=i/35.,r=2400+(branch<0?15000:18500)*t;
                const double bend=std::sin(12*t)*650.+branch*(6800*std::pow(std::max(0.,t-.34),1.3));
                const auto p=vent+Point{r,bend+side*(620*(1.-t))};
                return Corner{p,island.land_height(p)-72};
            };
            for(int i=0;i<35;++i){
                quad(bed(i,-1),bed(i+1,-1),bed(i+1,1),bed(i,1),0xa63c26);
                auto a=bed(i,-.40),b=bed(i+1,-.40),c=bed(i+1,.32),d=bed(i,.32);
                for(auto* q:{&a,&b,&c,&d})q->y-=12;
                quad(a,b,c,d,i%5?0xff963a:0xf9b34d);
            }
        }
    }
    void waterfall() {
        if(!visible(adv::falls_channel,108000))return;
        // Follow the clipped riverbank across the entire lip. The feeder runs
        // downhill over the rock shelf, then the curtain lands in the river.
        for(int i=0;i<9;++i){
            Point wet=adv::falls_channel+Point{(i-4)*620.,0},dry=wet+Point{0,15500};
            if(!island.ocean(wet) || island.ocean(dry))return;
            for(int j=0;j<14;++j){
                const auto mid=(dry+wet)*.5;
                if(island.ocean(mid))wet=mid;else dry=mid;
            }
            falls_lip[i]={wet+Point{0,-100},island.land_height(dry)-140};
        }
        has_falls=true;
        for(int i=0;i<8;++i){
            const auto a=falls_lip[i],b=falls_lip[i+1];
            const auto foot=[](Corner c){return Corner{c.p+Point{0,-540},508};};
            quad(a,b,foot(b),foot(a),i%3?0x8bcbd0:0xc2e6df);
            auto prev_a=a,prev_b=b;
            for(int j=1;j<=12;++j){
                const Point shift{std::sin(j*.19)*360.,j*390.};
                const auto edge=[&](Corner lip){const auto p=lip.p+shift;return Corner{p,island.land_height(p)-145};};
                const auto left=edge(a),right=edge(b);
                quad(prev_a,prev_b,right,left,i%3?0x77b7bc:0xb1deda);
                prev_a=left;prev_b=right;
            }
        }
        for(int side:{-1,1}){
            const auto shoulder=falls_lip[side<0?0:8].p;
            for(int i=0;i<3;++i){
                const auto p=shoulder+Point{side*(480.+530*i),-380.-140*(i%2)};
                crown(p,620,470+i*120,720+130*i,37+i,0xa18b73,true);
            }
        }
    }
    void storm(const adv::Front& front,Point eye,unsigned tick,bool detailed){
        if(front.rain<.12f)return;
        // Small airborne leaves and twigs move across the road with the gusts.
        const double time=double(tick)/adv::hz;
        for(int i=0;i<int(front.rain*55);++i){
            const double x=std::remainder(i*3481.-2850*std::cos(time*.58),10500.);
            const auto q=eye+Point{x,std::remainder(2123.*i+time*280.,9700.)};
            const double y=island.ground(q)-420-320*std::sin(i+time*3.);
            tri({q,y},{q+Point{48,10},y-22},{q+Point{78,0},y+8},i%2?0x987344:0x4d6246);
        }
        if(!front.funnel || adv::distance(front.center,eye)>65000)return;
        const auto first=vertices.size();
        const auto p=front.center;
        const auto base=island.water(p)?520.:island.ground(p);
        const auto rim=[&](int ring,int index){
            const double fraction=ring/16.,angle=index*.39269908+fraction*5.+time*1.8;
            const double radius=(700.+5600.*fraction*fraction+800.*std::pow(1.-fraction,12))*front.funnel;
            const Point tilt{3200*fraction+870.*std::sin(time+fraction*6),1400*fraction};
            return Corner{p+tilt+Point{std::cos(angle),std::sin(angle)}*radius,base+160.-fraction*16400};
        };
        for(int j=0;j<16;++j)for(int k=0;k<16;++k)
            quad(rim(j,k),rim(j+1,k),rim(j+1,k+1),rim(j,k+1),
                 mix(0x253242,0x667380,.22+.14*std::sin(k*2.1)+.27*j/16.+.21*std::cos(k*.393+time*1.8)));
        if(detailed){
            // Continuous, world-anchored particle paths. Dust fans out at ground
            // level while lighter fragments spiral up past the condensation column.
            for(unsigned i=0;i<380;++i){
                const auto seed=hash(i,93);
                const double t=std::fmod((seed%1000)*.001+time*(.14+(seed%37)*.002),1.);
                const bool dust=i<235;
                const double h=(dust?1850.:10400.)*t*t;
                const double a=seed*.001+time*(dust?1.3:2.1)+t*3.5;
                const Point dir{std::cos(a),std::sin(a)},tangent{-dir.z,dir.x};
                const double r=(1050.+(seed%2250)*(dust?1.5-t:.7)+h*.27)*front.funnel;
                const auto q=p+dir*r+Point{h*.11,0};
                const double size=(dust?180.+seed%340:42.+seed%107)*std::sin(t*3.14159265)*front.funnel;
                const auto color=dust?mix(0x756357,0x495a68,t+.12*std::sin(a)):i%3?0x423e39:0x535c3b;
                const double y=base-h;
                quad({q-tangent*size,y+size*.12},{q+dir*(size*.33),y-size*.46},
                     {q+tangent*size,y-size*.23},{q-dir*(size*.33),y+size*.41},color);
            }
        }
        for(int i=0;i<65;++i){
            const double a=i*2.4+time*2.2,h=std::fmod(i*770.+time*710.,5700.);
            const auto q=p+Point{std::cos(a),std::sin(a)}*((2100.+i*27.)*front.funnel);
            tri({q,base-h},{q+Point{152,45},base-h-83},{q+Point{-50,80},base-h+135},0x5d5046);
        }
        for(auto& vertex:std::span(vertices).subspan(first))vertex.finish=SurfaceFinish::storm;
    }
    void moving_landmarks(unsigned tick) {
        if(visible(adv::cinder_vent,145000)){
            const auto vent=adv::cinder_vent;const auto y=island.land_height(vent);
            for(int i=0;i<6;++i){
                const double t=((tick+31*i)%186)/186.;
                const auto drift=Point{-2700*t*t,6500*t*t+std::sin(t*5)*550};
                const auto r=(1000+2100*t)*std::sin(t*3.14159265);
                if(r>10)round_prop(vent+drift,y-900-7100*t,r,r*.70,mix(0x736b65,0xacb5b4,t));
            }
        }
        if(has_falls)for(int i=0;i<8;++i){
            const auto a=falls_lip[i],b=falls_lip[i+1];
            const auto mid=(a.p+b.p)*.5;const auto top=(a.y+b.y)*.5;
            const double t=((tick+13*i)%40)/40.,end=std::min(1.,t+.22);
            const auto streak=[&](double f,double x){return Corner{mid+Point{x,-35-540*f},std::lerp(top,508.,f)};};
            quad(streak(t,-35),streak(t,35),streak(end,35),streak(end,-35),0xe5f5e9);
            round_prop(mid+Point{0,-630-80*std::sin(t*6.28)},470,250,100+78*std::sin(t*3.14),0xdeeee2);
        }
    }
    void barn(Point door){
        // Face the approach from the north. Sink the foundation into the hill.
        const auto at=[&](double x,double z){return door+Point{x,z};};
        const double y=island.ground(door);
        constexpr unsigned timber=0xa44934,roof=0x424e59,trim=0xffdfa8;
        box(at(690,0),y+430,690,850,1320,timber,roof);
        for(int side:{-1,1}){
            const auto a=Corner{at(-104,side*953),y-876},b=Corner{at(1484,side*953),y-876};
            const auto c=Corner{at(1484,0),y-1340},d=Corner{at(-104,0),y-1340};
            quad(a,b,c,d,roof);quad(d,c,b,a,roof);
            const double x=side>0?1380:0;
            const Corner l{at(x,-850),y-889},m{at(x,0),y-1310},r{at(x,850),y-889};
            tri(l,m,r,timber);tri(r,m,l,timber);
            box(at(-20,side*384),y+120,16,30,820,trim,trim,false);
            box(at(-20,side*190),y+140,12,164,775,0x552f28,timber,false);
            const auto plank=[&](double z,double h){return Corner{at(-40,z*side),y-h};};
            quad(plank(18,30),plank(18,100),plank(353,601),plank(353,531),trim);
            quad(plank(353,531),plank(353,601),plank(18,100),plank(18,30),trim);
        }
        box(at(-26,0),y-630,26,447,68,trim,trim,false);
        box(at(-35,0),y-795,26,90,90,0xffbd42,trim,false);
    }
    void house(unsigned i){
        const auto& home=adv::homes[i];
        constexpr unsigned roofs[]{0xb74d37,0x277782,0x4c6375,0xb6793f,0x546895,0x657648};
        constexpr unsigned walls[]{0xffe5b4,0xf5c19b,0xe0bc91,0xffedc1,0xd7e6e3,0xe1d39d};
        // Stop at the curb on the cul-de-sac. The two rural lanes run up to the driveway end.
        const double curb=i<2?760.:i<4?2000.:0.;
        const double y=island.ground(home.bay()),length=std::abs(home.approach)-curb;
        const auto at=[&](double x,double z){return home.at(x,z);};
        const auto pad=[&](double x,double z){
            const auto p=at(x,z);
            return Corner{p,island.ground(p)-10.};
        };
        for(double z=-620;z<length;z+=300){
            const double next=std::min(z+300.,length);
            pave(pad(-455,z),pad(455,z),pad(455,next),pad(-455,next),z<520?0x757a7a:0xb9b09c);
        }
        // The garage has three collision walls. Leave the whole entrance and floor clear.
        box(at(0,-620),y+120,530,52,670,0x354654,roofs[i]);
        for(int sign:{-1,1}){
            box(at(sign*487,0),y+120,52,620,675,walls[i],roofs[i]);
            box(at(sign*485,627),y,53,15,535,0xffedd2,0xffedd2,false);
            box(at(sign*484,644),y-320,24,10,80,0xffc85b,0xfff4cd,false);
            box(at(sign*516,986),y+92,48,307,190,0x526e42,0x88a95d);
        }
        box(at(0,0),y-500,580,675,90,roofs[i],roofs[i],false);
        box(at(0,625),y-441,445,21,64,0xe3d9bb,0xe3d9bb,false);
        // Attached gabled house, front porch, window frames and chimney.
        const double h=i%2?1110.:870.;
        box(at(1170,-50),y+190,640,740,h+190,walls[i],walls[i]);
        for(int side:{-1,1}){
            const auto left=at(1170+side*710,-850),right=at(1170+side*710,750);
            const auto a=Corner{left,y-h},b=Corner{right,y-h},c=Corner{at(1170,750),y-h-365},d=Corner{at(1170,-850),y-h-365};
            quad(a,b,c,d,roofs[i]);quad(d,c,b,a,roofs[i]);
            const double z=side>0?691.:-791.;
            const Corner l{at(530,z),y-h},m{at(1170,z),y-h-350},f{at(1810,z),y-h};
            tri(l,m,f,walls[i]);tri(f,m,l,walls[i]);
            const double x=1170+side*407.;
            box(at(x,697),y-202,150,10,333,0xf8edcd,0xf8edcd,false);
            for(int k:{-1,1})box(at(x+k*63,712),y-230,53,8,279,0x426079,0x426079,false,SurfaceFinish::window_light);
        }
        box(at(1170,705),y,130,18,454,0x76523f,0x69402f,false);
        box(at(1170,786),y-472,278,140,45,roofs[i],roofs[i],false);
        box(at(1530,-370),y-h,85,92,430,0x9f6551,0x62463f,false);
        for(int j=0;j<4;++j)box(at(1170,940+j*185),y+10,168,82,25,0xc4bfa9,0xded5bc,false);
        tree(at(-940,-325),island.ground(at(-940,-325)),1060,i*37+1,i==2 || i==4);
    }
    void house_signs(const adv::Profile& profile){
        for(unsigned i=0;i<adv::homes.size();++i){
            const auto& house=adv::homes[i];
            if(!visible(house.bay(),30000))continue;
            const auto color=i==profile.home?0x6be4bc:profile.has_home(i)?0xbbd5ff:0xffc664;
            const double y=island.ground(house.bay());
            const auto panel=[&](double x,double h,double z){return Corner{house.at(x,z),y-h};};
            quad(panel(-160,576,602),panel(160,576,602),panel(160,838,602),panel(-160,838,602),0x183847);
            tri(panel(-128,719,608),panel(0,815,608),panel(128,719,608),color);
            quad(panel(-88,719,608),panel(88,719,608),panel(88,609,608),panel(-88,609,608),color);
            quad(panel(-28,674,612),panel(28,674,612),panel(28,607,612),panel(-28,607,612),0x183847);
        }
    }
    void dealerships() {
        for(const auto& shop:adv::vendors){
            const auto p=shop.building();
            if(!visible(p) || &shop==adv::vendors.data())continue; // The original garage already has a building.
            const bool air=shop.type==adv::Dealer::airport;
            const auto paint=dealer_paint[unsigned(shop.type)];
            const double y=island.land_height(p),w=air?1180:740,h=air?960:640;
            box(p,y+150,w,570,h+150,0xe1d6be,0x426074);
            box(p,y-h+85,w+60,620,95,paint,0x344859);
            box(p+Point{0,-573},y,w*.74,6,h*.72,0x2f4856,0x507080,false);
            for(int n:{-1,1})box(p+Point{w*.79*n,-590},y,27,20,h*.77,paint,paint,false);
            // The access road approaches the end wall, perpendicular to the doors.
            for(int j=-1;j<=1;++j){
                const auto window=p+Point{-w-12.,j*305.};
                box(window,y-h*.35,14,124,h*.34,0x305466,0x9ecacf,false,SurfaceFinish::window_light);
                box(window,y-h*.35,20,130,24,paint,paint,false);
            }
            if(shop.type==adv::Dealer::docks){
                // The pier runs out beside the launch lane, above the tidal shelf.
                for(int i=0;i<16;++i){
                    const auto pier=shop.bay+Point{1380.+i*300,690};
                    const double deck=std::lerp(y-60.,300.,std::clamp((i-6)/9.,0.,1.));
                    box(pier,deck+85,151,200,85,0x6c4939,i%2?0xc69465:0xdba975,false);
                    if(i%3==0)for(int side:{-1,1})
                        box(pier+Point{0,side*180.},670,26,26,780-deck,0x685141,0xffe3ad);
                }
            }
            // Tie the access road into a paved forecourt at the door.
            if(shop.type!=adv::Dealer::motors){
                const auto at=[&](int i,int j){
                    const Point q=shop.bay+Point{double(i*360),double(j*350)};
                    return Corner{q,island.ground(q)-16.};
                };
                for(int i=-2;i<(air?7:4);++i)for(int j=-3;j<3;++j){
                    pave(at(i,j),at(i+1,j),at(i+1,j+1),at(i,j+1),0x727980);
                }
            }
            if(!air)continue;
            const Point tower=p+Point{-980,1620};
            box(tower,y+180,190,184,1720,0xc4bfb3,0xe0dcd1);
            box(tower,y-1500,345,310,300,0x354e65,paint);
            box(tower,y-1800,35,35,260,0xd25242,0xffcc67);
            // Tessellate the runway against local ground, including the threshold stripes.
            const auto at=[&](double x,double z,double lift){
                const auto q=shop.bay+Point{3460+x,z};
                return Corner{q,island.ground(q)-lift};
            };
            const auto stripe=[&](double x,double z,double w,double l,double lift,unsigned color){
                pave(at(x,z,lift),at(x+w,z,lift),at(x+w,z+l,lift),at(x,z+l,lift),color);
            };
            for(int i=-57;i<57;++i){
                for(int lane=-2;lane<2;++lane)stripe(lane*625,i*480,625,480,38,0x4e5965);
                // Parallel taxiway, with turning pads at both thresholds.
                stripe(1250,i*480,std::abs(i)>46?1590:800,480,38,0x616d77);
                stripe(1328,i*480,44,480,53,0xffc759);
                if(!(i%3))stripe(-46,i*480,92,470,56,0xf7eccd);
                for(int side:{-1,1})stripe(side*1160.-15,i*480,30,480,56,0xffc759);
                if(std::abs(i)==55)for(int j=-4;j<=4;++j)stripe(j*240.-60,i*480,120,420,50,0xfff3d9);
            }
        }
    }
    void dealer_signs(const adv::Profile& profile,unsigned tick) {
        const double angle=1.570796327+tick*.09;
        const Point right{std::cos(angle),std::sin(angle)},normal{-right.z,right.x};
        for(const auto& shop:adv::vendors){
            const auto p=shop.building();
            if(!visible(p,48000))continue;
            const auto type=unsigned(shop.type);
            const unsigned rim=dealer_paint[type];
            const bool locked=profile.level()<shop.level();
            const double y=island.land_height(p)-(shop.type==adv::Dealer::airport?1840:1420)-50*std::sin(angle);
            const auto panel=[&](double x,double top,double w,double h,double depth,unsigned color){
                const auto a=p+right*x+normal*depth,b=a+right*w;
                quad({a,y+top},{b,y+top},{b,y+top+h},{a,y+top+h},color);
            };
            panel(-408,-348,816,696,0,locked?0x9ba8b2:rim);
            for(int side:{-1,1}){
                panel(-369,-310,738,620,side*7.,0x142e3a);
                if(locked){
                    panel(215,-445,130,120,side*19.,0xffefcb);
                    panel(245,-415,70,100,side*20.,0x142e3a);
                    panel(175,-350,210,156,side*21.,0xffefcb);
                }
                for(int j=0;j<7;++j)for(int i=0;i<9;++i)
                    if(dealer_icons[type][j]&(1<<i))panel((i-4.5)*72,(j-3.5)*72,73,73,side*14.,rim);
            }
            tri({p+right*100,y+405},{p-right*100,y+405},{p,y+545},rim);
        }
    }
#include "adventure_traffic_art.inc"
#include "adventure_showcase.inc"
#include "adventure_life.inc"
    void intersection(const adv::Junction& j){
        const auto& first=island.roads[j.arms.front().road];
        const Corner center{j.p,island.deck(j.p,first,1)-4.};
        const auto asphalt=pavement_color(first);
        // Use the exact border vertices of each incoming strip. Reverse the
        // far ends so every mouth runs counterclockwise around the junction.
        const auto mouth=[&](unsigned id){
            const auto& s=island.roads[id];
            if(s.trim_a && adv::distance(s.a,j.p)<1.)return section(s,s.trim_a,1.);
            auto row=section(s,adv::distance(s.a,s.b)-s.trim_b,1.);
            std::ranges::reverse(row);return row;
        };
        auto previous=mouth(j.arms.back().road);
        for(const auto& arm:j.arms){
            const auto row=mouth(arm.road);
            for(unsigned k=1;k<row.size();++k)pave(center,row[k-1],row[k],asphalt);
            // Round just the outside corner. No shoulders, posts or paint run
            // across the traffic lanes in the middle.
            const auto a=previous.back(),b=row.front();
            const auto x=(a.p-previous.front().p)*.5,y=(b.p-row.back().p)*.5;
            const auto na=x*(1./adv::distance({},x)),nb=y*(1./adv::distance({},y));
            auto last=a;auto outward=na;
            for(unsigned k=1;k<arm.corner.size();++k){
                const double t=double(k)/(arm.corner.size()-1),u=1.-t;
                const auto p=arm.corner[k];
                const Corner next=k+1==arm.corner.size()?b:Corner{p,island.deck(p,first,1)-4.};
                const auto normal=j.arms.size()==1?(p-j.p)*(1./adv::distance(p,j.p)):na*u+nb*t;
                pave(center,last,next,asphalt);
                roadside(last,next,outward,normal,adv::parkway);
                last=next;outward=normal;
            }
            previous=row;
        }
    }
    void jump_ramp(Point ring){
        const auto at=[&](double x,double t){
            const auto q=ring+Point{x,-adv::jump_gap-adv::jump_length*(1.-t)};
            return Corner{q,island.ground(q)-adv::jump_lift*t-5};
        };
        for(int i=0;i<8;++i){
            const double a=i/8.,b=(i+1)/8.;
            for(int sign:{-1,1}){
                const double x=sign*adv::jump_width;
                pave(at(0,a),at(x,a),at(x,b),at(0,b),0x445568);
                quad(at(x,a),at(x,b),land(at(x,b).p),land(at(x,a).p),i%2?0xfa9c58:0x243c4f);
                if(i%2==0){
                    const auto paint=[&](double u,double v){auto c=at(u,v);c.y-=10;return c;};
                    quad(paint(0,a+.09),paint(x*.87,a),paint(x*.87,a+.0625),paint(0,a+.1525),0xffcf70);
                }
            }
        }
    }
    void landmarks() {
        if(visible(adv::jet_course.finish))jump_ramp(adv::jet_course.finish);
        dealerships();
        volcano();waterfall();
        for(const auto& item:adv::pickups){
            if(!visible(item.p))continue;
            if(item.kind==adv::Find::gem && !island.water(item.p)){
                for(int sign:{-1,1}){
                    const auto q=item.p+Point{sign*530.,-700.};
                    tree(q,island.ground(q),1390,352+sign,false);
                }
            }
            if(item.kind==adv::Find::ring)jump_ramp(item.p);
        }
        const auto& sites=island.sites;
        for(const auto& j:island.junctions)if(visible(j.p,116000))intersection(j);
        for(unsigned i=adv::harbor_view;i<adv::site_count;++i){
            const auto p=sites[i];
            if(!visible(p))continue;
            // Stone distance markers stand on the shoulder. Keep the vista open.
            const auto nearby=island.nearby(p,1800);
            const auto leg=std::ranges::find_if(nearby,[&](unsigned j){return adv::distance(island.roads[j].a,p)<1.;});
            if(leg==nearby.end())continue;
            const auto& road=island.roads[*leg];
            const auto side=road.side_a;
            for(int j:{-1,1}){
                if(j==1 && (i==adv::pass_view || i==adv::ember_view))continue;
                const auto marker=p+side*(j*(road.width+240.));
                road_marker(marker,true);
            }
            const auto verge=p+side*(road.width+440.);
            const auto facing=p-verge;
            if(i==adv::pass_view)snowman(verge,facing*(1./std::hypot(facing.x,facing.z)));
            if(i==adv::ember_view)cactus(verge,660,12);
        }
        for(const auto& arena:island.arenas){
            if(!visible(arena.center,103000))continue;
            for(const auto& face:arena.faces){
                const auto vertex=[&](unsigned i){return Corner{face.points[i],face.height[i]};};
                tri(vertex(0),vertex(1),vertex(2),face.color);
            }
            const auto p=arena.entry;
            const auto y=island.deck(p,adv::access_road,1);
            const auto corner=[&](Point q){return Corner{q,island.deck(q,adv::access_road,1)-24.};};
            for(int k=0;k<16;++k){
                const auto edge=[&](int n){return p+Point{std::cos(n*.39269908),std::sin(n*.39269908)}*1650.;};
                const auto a=corner(edge(k)),b=corner(edge(k+1));
                tri(corner(p),a,b,0x777a72);
                if(island.water(p))quad(a,b,{b.p,560},{a.p,560},0x817e70);
            }
            for(int k=-3;k<3;++k)for(int row=0;row<2;++row){
                const auto at=[&](int n,int r){const auto q=p+Point{390.+r*112.,n*130.};
                    return Corner{q,island.deck(q,adv::access_road,1)-32.};};
                quad(at(k,row),at(k+1,row),at(k+1,row+1),at(k,row+1),(k+row)%2?0x34565d:0xf0dda7);
            }
            for(int sign:{-1,1})box(p+Point{0,sign*1020.},y,80,70,900,0x8eaaa8,0xdaaa69);
            box(p,y-870,94,1090,118,0x59818c,0xf2bd78);
        }
        // A permanent finish stripe and trackside posts also identify each public circuit.
        for(const auto& circuit:island.circuits){
            for(const auto& r:circuit.ramps){
                if(!visible(r.public_end))continue;
                const auto dir=r.outward();const Point side{-dir.z,dir.x};
                const auto post=r.public_end-dir*850.+side*720.;
                const double base=island.ground(post);
                box(post,base+15,23,23,480,0x596c6a,0xe6d9bb);
                for(int stripe=0;stripe<4;++stripe)for(int row=0;row<2;++row){
                    const auto a=post+side*((stripe-2)*88.),b=a+side*88.;
                    const double y=base-480.+row*88.;
                    const auto color=(stripe+row)%2?0x324951:0xe5d6ad;
                    quad({a,y},{b,y},{b,y+88},{a,y+88},color);
                    quad({a,y+88},{b,y+88},{b,y},{a,y},color);
                }
            }
        }
        if(visible(adv::harbor_start)){
            const auto trailer=adv::vendors.front().building();
            box(trailer,0,820,505,590,0xd7d4be,0xe6e1d0);
            box(trailer,-335,835,515,88,0xb45042,0xb45042);
            for(int j=-1;j<=1;++j)box(trailer+Point{490.*j,-510},-70,200,8,230,0x385365,0x637a80,false,SurfaceFinish::window_light);
        }
        for(auto& site:adv::barns)if(visible(site.door))barn(site.door);
        for(unsigned i=0;i<adv::homes.size();++i)if(visible(adv::homes[i].bay()))house(i);
        if(visible(sites[adv::terminal])){
            box(sites[adv::booth]+Point{1410,0},0,180,210,455,0xf4c475,0x7e413c);
            for(int sign:{-1,1}){
                // Lifting towers on the harbor approach.
                const Point tower{sign*1420.,6200};
                box(tower,0,180,260,150,0x687c80,0xc3bba4);
                box(tower,-150,92,155,1500,0xc15c43,0xf3be79);
                box(tower,-1650,145,205,170,0xeab579,0x854d40);
                box(tower+Point{0,-220},-1370,44,55,125,0xffcf73,0xffdd85);
                for(int j=0;j<4;++j){
                    const Point bollard{sign*1320.,2200.+j*875};
                    box(bollard,0,42,42,155,0xefe0a5,0xb65a45);
                }
                for(int j=0;j<5;++j){
                    // Leave both banks clear for the winch and its approach over the water.
                    if(sign<0 && j<3)continue; // Sightline to the arriving ferry.
                    const double quay_z=j<3?3400.+j*1080:adv::river_north+850.+(j-3)*1080;
                    const Point container{sign*(3200.+(j%2)*1100),quay_z};
                    const double base=-double(j%2)*340;
                    if(base<0)box(container,0,850,400,340,0x527f82,0x729397);
                    box(container,base,850,400,400,j%2?0xa64e3c:0x427a83,j%2?0xc88059:0x7d9a95);
                    for(int k=-3;k<=3;++k)box(container+Point{k*210.,-402},base-20,14,9,355,0x766e5b,0x9d9284);
                }
            }
            for(int x:{-6700,8500}){
                const Point crane{double(x),8200};box(crane,0,210,260,1900,0xd39842,0xf6bd66);
                box(crane,-1860,252,282,120,0x374855,0xffcb70);
            }
            for(int sign:{-1,1}){
                const Point shed{sign*7100.,2300};
                building(shed,660,1350,660,sign<0?0xb7af94:0x839d98,0x576a70);
                for(int j=0;j<5;++j)box(shed+Point{sign*661.,-1020.+j*480},-260,8,90,195,0x455b60,0xa0ae9c);
            }
        }
        for(unsigned i=adv::quarry;i<=adv::lighthouse;++i)if(visible(sites[i])){
            const auto p=sites[i];arch(p,0xc45e46+i*0x030800);
            const auto landmark=p+Point{2300,1600};const double y=island.ground(landmark);
            if(i==adv::lighthouse){
                for(int j=0;j<6;++j)box(landmark,y-j*470,430-j*42,430-j*42,470,j%2?0xb74e46:0xeee3bc,0xc3b993);
                box(landmark,y-2820,280,280,350,0xffcb70,0x89594b);cone(landmark,y-3170,430,330,0x963c3b);
            }else if(i==adv::quarry){
                for(int j=0;j<4;++j)box(landmark+Point{j*960.,0},y,430,530,350+j*240,0xa76e4e,0xd1a66d);
                box(landmark,y-1750,1900,90,110,0xdea448,0xefd081);box(landmark,y,85,155,1900,0xad7c36,0xe9bd63);
            }else if(i==adv::ridge){box(landmark,y,680,510,530,0x875b41,0x574b3e);cone(landmark,y-520,970,430,0x964f42);}
        }
    }
public:
    IslandScenery(const adv::Island& map,Point local_origin,bool trace,double local_datum=0,bool coastal_trees=false)
        :island(map),origin(local_origin),datum(local_datum),segments(map.nearby(local_origin,120000)) {
        for(const auto& site:map.activity)if(visible(site.p,85000))local_sites.push_back(&site);
        terrain();roads(false,0);countryside();landmarks();railway();roadside_activity();
        for(const auto& c:island.circuits)if(at_origin(c.origin))for(const auto& [t,id]:c.trees){
            if(c.index==unsigned(srf::CourseId::easy_ride) && !coastal_trees)continue;
            auto trunk=t;
            trunk.base=island.surface(t.p,t.base,1.,false).y;
            contacts_.tree(trunk);
            trees.emplace(adv::tree_key(t.p),Tree{t.p,trunk.base,t.height,id,false,0,0});
        }
        if(trace)shadows=ray_shadows::Tree({},vertices);
    }
    Point center() const{return origin;}
    void seat(std::span<RenderVehicle> cars) const {
        const PresentationRoad street;
        for(auto& car:cars){
            auto one=std::span(&car,1);
            const auto cell=paving.find({tile(car.position[0]),tile(car.position[2])});
            if(cell!=paving.end())street.seat_vehicles(one,cell->second);
            if(!leaves.empty())street.seat_vehicles(one,leaves);
        }
    }
    // Flight and watercraft meshes are in metres with Y up. Keep the same island
    // origin and datum as the roads even while a new chunk is loading.
    std::span<const GpuVertex> with_craft(std::size_t base,const adv::Craft& c,unsigned tick){
        vertices.resize(base);
        if(c.item==adv::helicopter){
            rotorcraft(c.p,c.height,tick,float(std::sin(c.yaw)),float(std::cos(c.yaw)),c.pitch,c.bank);
            return vertices;
        }
        if(c.flying()){
            srf::flight::Craft jet{};
            jet.yaw=float(c.yaw);jet.pitch=float(c.pitch);jet.bank=float(c.bank);
            jet.speed=float(c.speed);
            flight_art::jet(vertices,jet,c.item==adv::solar_tern?3:0);
        }else{
            srf::watercraft::Ski ski{};
            ski.yaw=float(c.yaw);ski.pitch=float(c.pitch);ski.roll=float(c.bank);
            const bool stand=c.item==adv::switchback;
            watercraft_art::ski_model(vertices,ski,stand?srf::watercraft::Model::switchback:srf::watercraft::Model::skimmer,stand?1:0);
        }
        constexpr float scale=float(90./(flight_art::scale*island_render_radius));
        for(auto& v:std::span(vertices).subspan(base)){
            v.x=v.x*scale+float((c.p.x-origin.x)/island_render_radius);
            v.y=v.y*scale+float((datum-c.height)/island_render_radius);
            v.z=v.z*scale+float((c.p.z-origin.z)/island_render_radius);
        }
        // These models normally use the flight renderer's two-sided draw pass.
        // Island actors are back-face culled, including the mirrored wing and hull.
        const auto end=vertices.size();
        vertices.reserve(end+(end-base));
        for(auto i=base;i<end;i+=3)
            vertices.insert(vertices.end(),{vertices[i+2],vertices[i+1],vertices[i]});
        if(!c.flying() && c.speed>1.){
            const Point nose{std::sin(c.yaw),std::cos(c.yaw)},right{nose.z,-nose.x};
            const double y=(island.ocean(c.p)?525.:140.)-9.;
            for(int side:{-1,1}){
                const auto start=c.p+right*(side*42.);
                const auto tail=start-nose*(c.speed*33.)+right*(side*c.speed*11.);
                tri({start,y},{tail,y},{tail+right*(side*54.),y},tick%4<2?0xb3ddd6:0x81c5c5);
            }
        }
        return vertices;
    }
    std::span<const GpuVertex> with_social(std::size_t base,const adv::Party& party,Point eye){
        vertices.resize(base);
        const auto& r=party.social;
        using Mode=adv::SocialMode;
        if(r.result)return vertices;
        if(auto goal=adv::unpack_pin(r.goal);goal && adv::distance(*goal,eye)<43000. && r.mode!=Mode::skill){
            const auto first=vertices.size();
            const auto radius=r.mode==Mode::hill?4050.:r.mode==Mode::photo?1800.:r.mode==Mode::race?1350.:3600.;
            const auto edge=[&](unsigned i,double offset){
                const auto angle=(i%48)*6.28318530718/48;
                const auto p=*goal+Point{std::sin(angle),std::cos(angle)}*(radius+offset);
                return Corner{p,island.ground(p)-24.};
            };
            for(unsigned i=0;i<48;++i){
                const unsigned ink=i%2?0xfff3cc:0x48f5d8;
                const auto a=edge(i,0);
                quad(a,edge(i+1,0),edge(i+1,65),edge(i,65),ink);
                if(!(i%6))box(a.p,a.y,28,28,285,ink,0xffdb64,false);
            }
            finish_from(first,SurfaceFinish::wayfinding);
        }
        for(unsigned i=0;i<adv::Party::slots;++i){
            if(!(r.members&(1u<<i)))continue;
            if(auto p=adv::unpack_pin(r.patrol[i]);p && adv::distance(*p,eye)<43000.){
                const auto yaw=r.yaw[i]*6.28318530718/256.;
                adv::Motorist car{};
                car.forward={-std::sin(yaw),std::cos(yaw)};
                car.p=*p;car.y=island.ground(*p);car.paint=6;
                motorist(car,1.,eye);
                const auto across=Point{car.forward.z,-car.forward.x};
                for(int side:{-1,1}){
                    const bool flash=(r.ticks%6<3)==(side<0);
                    const unsigned lamp=side<0?0xff2731:0x146dff;
                    box(*p+across*(42.*side)-car.forward*20.,car.y-150,34,26,34,
                        flash?lamp:0x192139,flash?0xfff5de:lamp,false);
                }
            }
            const bool infected=r.mode==Mode::infection && (r.marked&(1<<i));
            if(i==party.seat() || !(infected || (r.mode==Mode::convoy && i==0)))continue;
            const auto driver=party.drivers[i].pose();
            if(adv::distance(driver.p,eye)>43000.)continue;
            const auto y=driver.y-430.;
            const unsigned ink=infected?0xff3243:0xffcb45;
            for(Point v:{Point{110,0},Point{0,110}})
                tri({driver.p+v,y},{driver.p-v,y},{driver.p,y+145.},ink);
        }
        return vertices;
    }
    void group_camera(const Renderer& renderer,std::span<const RenderVehicle> cars,const adv::Party& party) const {
        std::array<float,3> center{};
        for(const auto& car:cars)for(unsigned j=0;j<3;++j)center[j]+=car.position[j]/float(cars.size());
        float radius=0;
        for(const auto& car:cars)radius=std::max(radius,std::hypot(car.position[0]-center[0],car.position[2]-center[2]));
        const auto target=renderer.normalize_world(center);
        controls.target_x=target[0];controls.target_y=target[1];controls.target_z=target[2];
        controls.yaw=float(party.drivers[0].yaw*6.28318530718/65536.+3.45);
        if(const auto pin=adv::unpack_pin(party.social.goal)){
            for(unsigned i=0;i<adv::sightlines.size();++i)if(adv::distance(*pin,island.sites[adv::harbor_view+i])<100.){
                const auto look=adv::sightlines[i]-*pin;
                controls.yaw=float(-std::atan2(look.x,look.z));
            }
        }
        controls.pitch=-.32f;controls.zoom=1.85f;
        controls.distance=renderer.normalized_distance(820.f+radius*2.05f);
    }
    std::span<const GpuVertex> with_life(std::size_t base,const adv::SharedWorld& world,unsigned ferry,
                                        double alpha,Point eye){
        vertices.resize(base);
        const auto fraction=alpha-1.;
        passenger_train(world.schedule.train(fraction));
        airliner(world.schedule.plane(fraction));
        ferry_boat(adv::ferry_at(ferry+fraction));
        local_activity(world.tick+fraction,eye);
        return vertices;
    }
    // The host clock positions patrol cars. Once challenged, all players see
    // the same car and hazard front on the ordered GPS route.
    void mission_scenery(const adv::Session& s,Point eye,unsigned tick){
        const auto rival=[&](adv::Event e,adv::TrackPose at,bool waiting){
            if(adv::distance(eye,at.p)>43000)return;
            adv::Motorist car;
            const auto yaw=-at.yaw*6.28318530718/65536.;
            car.forward={std::sin(yaw),std::cos(yaw)};
            car.p=at.p;car.y=at.y;car.paint=e==adv::shore_rival?0:2;
            motorist(car,1.,eye);
            const auto first=vertices.size();
            const auto h=at.y-390.-42.*std::sin(tick*.21);
            const auto side=Point{car.forward.z,-car.forward.x};
            for(int sign:{-1,1}){
                const auto edge=at.p+side*(135.*sign);
                quad({edge,h-100},{edge,h-32},{at.p,h+68},{at.p,h},waiting?0xff5979:0xffbd42);
            }
            finish_from(first,SurfaceFinish::wayfinding);
        };
        if(!s.active){
            if(!s.race && !s.dispatch)for(auto e:{adv::shore_rival,adv::bay_rival})
                if(s.profile.unlocked(e))rival(e,island.patrol(e,tick),true);
            return;
        }
        const auto e=*s.active;
        if(!adv::mission(e) || !s.pursuit || e==adv::delivery)return;
        const auto& route=island.sprints[adv::sprint_index(e)];
        const double along=route.length()*s.chase_progress();
        if(adv::roaming(e)){
            rival(e,island.on_sprint(e,std::min(along,route.length()+1200.),-230.),false);
            return;
        }
        const bool snow=e==adv::avalanche;
        const auto first=vertices.size();
        // A rolling wall follows the road. Smaller falls on the shoulders
        // signal the approaching front even with the chase camera facing away.
        const auto wave=s.challenger();
        const auto dir=route.at(along+200)-route.at(along-200);
        const auto f=dir*(1./std::max(1.,adv::distance(dir,{})));
        const Point side{f.z,-f.x};
        const auto time=s.pursuit_ticks();
        if(visible(wave,62000)){
            for(int j=0;j<3;++j)for(int k=-5;k<=5;++k){
                const auto p=wave+side*(k*690.)-f*(j*1150.+250.*std::sin(time*.35+k));
                const auto height=1050.+j*860.+390.*std::sin(k*5.+time*.27);
                crown(p,island.ground(p)+340.,1040,height,117+k+13*j,
                      snow?(j?0xe2f8ff:0x9dbbd3):(j?0x5e3433:0xff5620),false);
            }
        }
        for(unsigned j=0;j<route.path.size();j+=3){
            const auto p=route.path[j];
            if(!visible(p,41000))continue;
            const auto v=route.at(route.distances[j]+220)-route.at(route.distances[j]-220);
            const auto verge=Point{v.z,-v.x}*((j%2?1.:-1.)/std::max(1.,adv::distance(v,{})));
            for(unsigned k=0;k<6;++k){
                const double t=((time+j*17+k*5)%32)/32.;
                const auto q=p+verge*(3100.-1900.*t+k*95.);
                const auto h=snow?3200.*(1-t*t):13500.*t*(1.-t);
                crown(q,island.ground(q)-h,110.+k*23,200.,j+k,snow?0xe0f3ff:0xff8b2b,false);
            }
        }
        finish_from(first,snow?SurfaceFinish::storm:SurfaceFinish::wayfinding);
    }
    void showdown_camera(const Renderer& renderer,const adv::Session& s,double alpha) const {
        if(!s.pursuit_finished() || (race_camera.view!=RaceCamera::chase && race_camera.view!=RaceCamera::far_chase))return;
        const auto e=*s.active;
        if(!s.pursuit->won)return;
        const auto finish=island.gates[e].back();
        const auto prev=adv::mission(e)?island.gates[e][island.gates[e].size()-2]:adv::challenge(e).start;
        const auto v=(finish-prev)*(1./adv::distance(finish,prev));
        const bool jet=e==adv::jet_dash;
        const double t=(s.pursuit->finish_ticks+alpha)/adv::CircuitRace::celebration;
        // A wide trackside shot keeps the crossing and the departing rival in frame.
        const auto focus=finish+v*(jet?4500.*t:1000.*t);
        const auto target=renderer.normalize_world({float(focus.x-origin.x),
            float(island.ground(finish)-datum-(jet?750.+1500.*t:400.)),float(focus.z-origin.z)});
        controls.target_x=target[0];controls.target_y=target[1];controls.target_z=target[2];
        controls.yaw=float(-std::atan2(v.x,v.z)+1.04+.28*t);
        controls.pitch=jet?-.24f:-.52f;
        controls.distance=renderer.normalized_distance(float((jet?7700.:6250.)+1500.*t));
        controls.zoom=1.65f;
    }
    std::span<const GpuVertex> with_traffic(std::size_t base,std::span<const adv::Motorist> traffic,double alpha,Point eye){
        vertices.resize(base);
        for(const auto& car:traffic)motorist(car,alpha,eye);
        return vertices;
    }
#include "adventure_rescue.inc"
    const adv::Roadside& contacts() const{return contacts_;}
    bool at_origin(Point p) const{return p.x==origin.x && p.z==origin.z;}
    void install(Renderer& renderer,bool native=false,const adv::Drive* drive=nullptr){
        if(landscape.empty())landscape.swap(vertices);
        bool removed=false;
        if(drive)for(const auto& [key,fall]:drive->fallen()){
            const auto it=trees.find(key);
            if(it==trees.end() || !it->second.count)continue;
            auto& t=it->second;
            std::fill_n(landscape.begin()+t.first,t.count,GpuVertex{});
            t.count=0;removed=true;
        }
        applied_falls=drive?drive->fallen().size():0;
        if(removed && !native && renderer.trace_course())shadows=ray_shadows::Tree({},landscape);
        renderer.set_island_landscape(landscape,origin,shadows,native?&island:nullptr,datum,lamps);
        shadows={};
    }
    bool trees_changed(const adv::Drive& d)const{return applied_falls!=d.fallen().size();}
    void clear_chase(const Renderer& renderer,const RenderVehicle& car,double lowered) const {
        if(race_camera.mounted() || controls.distance<=0)return;
        const Point start=origin+Point{car.position[0],car.position[2]};
        // Keep the native camera on roads and inside tunnels. On a bank the
        // chase arm needs clearance against the same terrain as the tyres.
        if(const auto c=island.venue_at(start,500.)){
            const auto base=c->pavement(start,datum+car.position[1],true);
            if(base && !base->dirt)return;
        }
        const float unit=renderer.normalized_distance(1.f);
        const double distance=controls.distance/unit,behind=distance*std::cos(controls.pitch);
        const Point backward{std::sin(controls.yaw),-std::cos(controls.yaw)};
        const double target=datum+(renderer.normalize_world({0,0,0})[1]-controls.target_y)/unit;
        const double original=-distance*std::sin(controls.pitch);
        double lift=original;
        for(double t:{.25,.5,.75,1.}){
            const auto eye=start+backward*(behind*t);
            const auto road=island.surface(eye,target,lowered,true);
            lift=std::max(lift,(target-road.y)/t+100.);
        }
        if(lift>original){
            controls.pitch=float(-std::atan2(lift,behind));
            controls.distance=renderer.normalized_distance(float(std::hypot(lift,behind)));
        }
    }
    void localize(RenderVehicle& pose,Point simulation_origin) const {
        const auto delta=simulation_origin-origin;
        const auto translate=[&](auto& p){p[0]+=float(delta.x);p[1]-=float(datum);p[2]+=float(delta.z);};
        translate(pose.position);
        for(auto& sprite:pose.sprites)translate(sprite.position);
    }
    std::span<const GpuVertex> actors(const adv::Session& session,double lowered,unsigned tick,
                                      const adv::Drive* drive=nullptr,const adv::Front* front=nullptr,bool detailed=false){
        vertices.clear();moving=true;leaves.clear();
        if(drive)fallen_trees(*drive);
        roads(true,lowered);
        moving_landmarks(tick);
        if(front && drive)storm(*front,drive->position(),tick,detailed);
        if(drive)mission_scenery(session,drive->position(),tick);
        const auto markers=vertices.size();
        dealer_signs(session.profile,tick);
        house_signs(session.profile);
        for(unsigned i=0;i<island.circuits.size();++i){
            const auto& c=island.circuits[i];
            for(unsigned j=0;j<c.ramps.size();++j){
                const auto& r=c.ramps[j];
                const bool closed=session.race && session.race->id==i;
                const auto p=closed?r.barrier():c.parking();
                // An imported circuit keeps its scenery origin for the entire race.
                // Its outer gates must remain visible when the car drives up to them.
                if(!closed && (session.race || j!=0 || (!visible(p,36000) && !visible(c.origin,1.))))continue;
                const auto dir=r.outward();const Point side{-dir.z,dir.x};
                const auto at=[&](double x,double z,double height){
                    const auto q=p+side*x+dir*z;
                    return Corner{q,island.deck(q,adv::access_road,1)-height};
                };
                if(closed){
                    const auto rails=island.exit_barriers(r);
                    const auto& wall=rails.front();
                    const auto board=[&](double t,double h){
                        return Corner{{std::lerp(wall.a.x,wall.b.x,t),std::lerp(wall.a.z,wall.b.z,t)},
                                      std::lerp(wall.a.y,wall.b.y,t)-h};
                    };
                    for(int stripe=0;stripe<8;++stripe){
                        const double a=stripe/8.,b=(stripe+1)/8.;
                        quad(board(a,45),board(b,45),board(b,175),board(a,175),stripe%2?0xebd8ac:0xc95540);
                    }
                    for(auto t:{.02,.98}){const auto foot=board(t,0.);box(foot.p,foot.y,32,55,180,0x555552,0xecc17f);}
                    for(auto i:{1,2}){
                        const auto& rail=rails[i];
                        const Point a{double(rail.a.x),double(rail.a.z)},b{double(rail.b.x),double(rail.b.z)};
                        quad({a,double(rail.top_a)},{b,double(rail.top_b)},
                             {b,double(rail.top_b+55)},{a,double(rail.top_a+55)},0xe6b574);
                        const double h=rail.a.y-rail.top_a;
                        box(a,rail.a.y,24,24,h,0x555552,0xecc17f);
                    }
                }else if(!session.race){
                    const unsigned color=session.profile.level()>=c.required_level()?0x71dbb7:0xd9a563;
                    for(int k:{-1,1})quad(at(k*390,-430,12),at(k*424,-430,12),at(k*424,430,12),at(k*390,430,12),color);
                    for(int k=0;k<8;++k){
                        const double x=-424.+106*k;
                        quad(at(x,350,13),at(x+106,350,13),at(x+106,432,13),at(x,432,13),k%2?0x34464b:0xf5ebca);
                    }
                    const auto pole=at(640,350,0);box(pole.p,pole.y,22,22,680,0xf2e5be,0xf2e5be);
                    for(int x=0;x<4;++x)for(int y=0;y<2;++y)
                        quad(at(640+x*95,350,680-y*95),at(735+x*95,350,680-y*95),at(735+x*95,350,585-y*95),at(640+x*95,350,585-y*95),(x+y)%2?0x354752:color);
                }
            }
        }
        if(!session.active && !session.race)for(unsigned i=0;i<adv::pickups.size();++i){
            const auto& item=adv::pickups[i];
            if(session.profile.collected(i) || !visible(item.p,60000))continue;
            const auto p=item.p;
            const bool ring=item.kind==adv::Find::ring;
            const double y=(island.water(p)?525.:island.ground(p))-(ring?760.:295.+40*std::sin(tick*.18+i));
            const double spin=ring?0:tick*.12;
            const Point side{std::cos(spin),std::sin(spin)};
            const auto rim=[&](int k,double radius){
                const double a=k*3.14159265/8.;
                return Corner{p+side*(radius*std::cos(a)),y+radius*std::sin(a)};
            };
            if(item.kind==adv::Find::gem){
                const auto edge=[&](int k){return Corner{p+Point{std::sin(spin+k*1.0472),std::cos(spin+k*1.0472)}*175.,y-36};};
                for(int k=0;k<6;++k){
                    tri({p,y-184},edge(k),edge(k+1),k%2?0xbffff2:0x53e3de);
                    tri({p,y+218},edge(k),edge(k+1),k%2?0x12b1a9:0x208197);
                }
            }else for(int k=0;k<16;++k){
                const double radius=ring?565.:185.;
                quad(rim(k,radius),rim(k+1,radius),rim(k+1,radius-62),rim(k,radius-62),
                     ring?(k%4?0xff5ba4:0xffefd3):(k<8?0xf09a37:0xffeb87));
                if(!ring)tri(rim(k,123),rim(k+1,123),{p,y},0xffc642);
            }
        }
        if(!session.active && !session.race){
            if(!session.dispatch)for(const auto& c:adv::challenges){
                skill_gate(c,c.start,c.forward());
                if(c.zone()){
                    skill_gate(c,c.bend,c.forward(),true);
                    skill_gate(c,c.finish,(c.finish-c.bend)*(1./adv::distance(c.finish,c.bend)));
                }
            }
            sprint_gate(adv::ferry_dash,0);
            for(unsigned e=adv::sound_sprint;e<adv::event_count;++e)sprint_gate(adv::Event(e),0);
        }
        if(session.sprint || session.pursuit)sprint_gate(*session.active,session.gate+1);
        else if(session.active && visible(session.target())){
            const auto goal=session.target();
            if(*session.active==adv::star_run)star(goal,island.ground(goal)-420,tick);
            else arch(goal,0x4cb19d);
        }
        finish_from(markers,SurfaceFinish::wayfinding);
        return vertices;
    }
};
}
