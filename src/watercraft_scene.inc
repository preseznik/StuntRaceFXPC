namespace {
namespace watercraft_art {
using namespace flight_art;
using srf::watercraft::land_height;
using srf::watercraft::WaveField;

Color blend(Color a,Color b,float t) {
    return {std::lerp(a.r,b.r,t),std::lerp(a.g,b.g,t),std::lerp(a.b,b.b,t)};
}

void rock_arch(Mesh& out) {
    using srf::watercraft::Course;
    const auto center=Course::arch_center(),forward=Course::ramps[2].direction;
    const Vec side{forward.z,0,-forward.x};
    constexpr unsigned facets=20;
    const auto point=[&](unsigned i,unsigned ring) {
        const auto angle=tau*(i%facets)/facets;
        const bool inside=ring==1 || ring==2;
        const auto rough=inside?1.f:1.f+.23f*(noise(i%facets+17)-.5f);
        const auto cosine=std::cos(angle),sine=std::sin(angle);
        const auto x=inside?cosine*Course::arch_half_width:cosine*(cosine<0?16.8f:13.6f)*rough-1.6f*sine;
        const auto y=inside?sine*Course::arch_half_height:sine*(11.7f-1.7f*cosine)*rough;
        const auto z=(ring<2?-1.f:1.f)*(inside?3.5f:5.f+noise(i%facets+27)*2.1f);
        return center+side*x+Vec{0,y,0}+forward*z;
    };
    for(unsigned i=0;i<facets;++i)for(unsigned ring=0;ring<4;++ring) {
        const auto next=(ring+1)%4;
        const auto color=ring==1?rgb(0x60564a):ring==3 && i<10?rgb(0x8c896e):rgb(0xb3a38b);
        quad(out,point(i,ring),point(i+1,ring),point(i+1,next),point(i,next),
            tint(color,.85f+.25f*noise(i*4+ring)),Material::rock);
    }
    for(float sign:{-1.f,1.f})
        stone(out,center+side*(sign*12.f)-Vec{0,6.6f,0},{7.f,4.0f,9.f},rgb(0x807b67));
    stone(out,center-side*16.5f-forward*3.f-Vec{0,6.f,0},{6.7f,4.2f,7.3f},rgb(0x968363));
    stone(out,center+side*13.8f+forward*4.f-Vec{0,6.3f,0},{6.f,3.8f,6.9f},rgb(0xa38e71));
}

Mesh atoll() {
    Mesh land;
    constexpr int tile=5,extent=95;
    const auto sample=[](float x,float z){return Vec{x,land_height(x,z),z};};
    const auto face=[&](Vec a,Vec b,Vec c,unsigned key) {
        if(std::max({a.y,b.y,c.y})<-1.8f)return;
        const auto center=(a+b+c)*(1.f/3);
        const auto normal=unit(cross(b-a,c-a));
        const auto is_rock=center.y>9 && (normal.y<.89f || center.y>48);
        const auto material=center.y<3?Material::sand:is_rock?Material::rock:Material::grass;
        const auto color=center.y<3?rgb(0xffda8b):is_rock?rgb(0xada179):rgb(center.y<16?0x4c974a:0x317559);
        triangle(land,a,b,c,tint(color,.83f+.16f*normal.y+.14f*noise(key)),material);
    };
    for(int z=-extent;z<extent;++z)for(int x=-extent;x<extent;++x) {
        const float u=float(x*tile),v=float(z*tile);
        const auto a=sample(u,v),b=sample(u,v+tile),c=sample(u+tile,v+tile),d=sample(u+tile,v);
        const auto key=unsigned((z+extent)*extent*2+x+extent)*2;
        face(a,b,c,key);face(a,c,d,key+1);
    }
    // Leaning palms bunch along the beach and around the small northern cay.
    for(unsigned i=0;i<200;++i) {
        const auto angle=tau*noise(i*3+12),radius=.76f+.24f*noise(i*3+13);
        Vec base{203*radius*std::cos(angle),0,-12+130*radius*std::sin(angle)};
        if(i>173)base={-151+31*std::cos(angle),0,254+17*std::sin(angle)};
        base.y=land_height(base.x,base.z);
        if(base.y<.9f || base.y>20)continue;
        const auto tall=7+5*noise(i+90);
        const auto crown=base+Vec{2*std::cos(angle),tall,2*std::sin(angle)};
        quad(land,base+Vec{-.65f,0,0},base+Vec{.65f,0,0},crown+Vec{.22f,0,0},crown-Vec{.22f,0,0},rgb(0xa3673c),Material::rock);
        quad(land,base+Vec{0,0,-.52f},base+Vec{0,0,.52f},crown+Vec{0,0,.2f},crown-Vec{0,0,.2f},rgb(0x79502c));
        for(unsigned leaf=0;leaf<6;++leaf) {
            const auto theta=tau*leaf/6+angle;
            const Vec along{std::cos(theta),0,std::sin(theta)},side{-along.z,0,along.x};
            const auto bend=crown+along*3.4f+Vec{0,1.3f,0};
            quad(land,crown,bend+side*1.35f,crown+along*6.2f-Vec{0,1.65f,0},bend-side*1.35f,
                rgb(leaf%2?0x286744:0x53963b));
        }
    }
    const auto lantern=Vec{213,land_height(213,-110),-110};
    box(land,lantern+Vec{-3,-2,-3},lantern+Vec{3,15,3},rgb(0xf3ddad),rgb(0xfff0cc),Material::sand);
    for(float y:{5.f,11.f})
        box(land,lantern+Vec{-3.06f,y,-3.06f},lantern+Vec{3.06f,y+2,3.06f},rgb(0xbb573e),rgb(0xdc7350));
    box(land,lantern+Vec{-3.9f,15,-3.9f},lantern+Vec{3.9f,16,3.9f},rgb(0xc3b99f),rgb(0xe4cfac),Material::metal);
    box(land,lantern+Vec{-2.45f,16,-2.45f},lantern+Vec{2.45f,19,2.45f},rgb(0xe8c46a),rgb(0x344c5c));
    stone(land,lantern+Vec{0,19,0},{3.6f,2.4f,3.6f},rgb(0x314757));

    // The trade post and its jetty mark the sheltered side of the main island.
    for(int i=0;i<4;++i) {
        const float x=-22+15.f*i,z=-111.f+3.f*i,y=land_height(x,z);
        box(land,{x-4,y-.6f,z-3},{x+4,y+4.4f,z+3},rgb(0xf4dfa4),rgb(0xf2dca6),Material::sand);
        quad(land,{x-5,y+4,z-4},{x+5,y+4,z-4},{x+5,y+6.6f,z},{x-5,y+6.6f,z},rgb(i%2?0x398d9b:0xd3684a));
        quad(land,{x-5,y+6.6f,z},{x+5,y+6.6f,z},{x+5,y+4,z+4},{x-5,y+4,z+4},rgb(i%2?0x255f73:0xac4838));
    }
    box(land,{63,1.6f,-153},{69,2.3f,-112},rgb(0x6d4e36),rgb(0xaf8457),Material::metal);
    box(land,{57,1.6f,-160},{74,2.3f,-153},rgb(0x664a37),rgb(0xbc9361),Material::metal);
    for(int z=-157;z<-116;z+=7)for(float x:{63.4f,68.6f})
        box(land,{x-.28f,-2,float(z)-.28f},{x+.28f,2.7f,float(z)+.28f},rgb(0x715235),rgb(0xddbc81));
    rock_arch(land);
    return land;
}

void ocean(Mesh& out,Vec center,const WaveField& water,float seconds) {
    // A close grid resolves the physical waves. Spaced-out rows remain joined
    // to the same triangles as the grid stretches to the horizon.
    constexpr std::array offsets{-8200.f,-2600.f,-1000.f,-460.f,-220.f,-129.f,-87.f,-68.f,-56.f,-48.f,-41.f,-35.f,
        -30.f,-25.f,-21.f,-17.5f,-14.f,-10.5f,-7.f,-3.5f,0.f,3.5f,7.f,10.5f,14.f,17.5f,21.f,25.f,30.f,
        35.f,41.f,48.f,56.f,68.f,87.f,129.f,220.f,460.f,1000.f,2600.f,8200.f};
    constexpr auto count=offsets.size();
    std::array<GpuVertex,count*count> vertices{};
    const auto snap=[](float position){return std::floor(position/3.5f+.5f)*3.5f;};
    for(std::size_t row=0;row<count;++row)for(std::size_t col=0;col<count;++col) {
        const auto x=snap(center.x)+offsets[col],z=snap(center.z)+offsets[row];
        const auto wave=water.sample(x,z,seconds);
        const auto distance=std::max(std::abs(offsets[col]),std::abs(offsets[row]));
        const auto detail=std::clamp((235-distance)/170,0.f,1.f);
        const auto shallow=std::clamp(1+land_height(x,z)/6.7f,0.f,1.f);
        auto color=blend(rgb(0x1b638e),rgb(0x56cfb0),shallow);
        const auto& vortex=srf::watercraft::Course::whirlpool;
        const auto pool=std::max(0.f,1-std::hypot(x-vortex.x,z-vortex.z)/srf::watercraft::Course::whirlpool_radius);
        color=blend(color,rgb(0x133b60),pool*.78f);
        color=tint(color,std::clamp(1+detail*(.16f*wave.height-.24f*wave.dx-.21f*wave.dz),.52f,1.30f));
        const auto crest=std::clamp((wave.height-.76f)*.53f,0.f,.62f);
        const auto whitecap=std::clamp((wave.swell-.90f)*.82f,0.f,.83f);
        color=blend(color,rgb(0xd7fff3),std::max(crest*.63f,whitecap)*detail*(1-.34f*shallow));
        vertices[row*count+col]={x*scale,wave.height*detail*scale,z*scale,color.r,color.g,color.b,x,z,float(Material::water)};
    }
    for(std::size_t row=0;row+1<count;++row)for(std::size_t col=0;col+1<count;++col) {
        const auto a=row*count+col,b=a+count;
        out.insert(out.end(),{vertices[a],vertices[b],vertices[b+1],vertices[a],vertices[b+1],vertices[a+1]});
    }
}

void whirlpool(Mesh& out,const WaveField& water,float seconds) {
    using srf::watercraft::Course;
    for(unsigned strand=0;strand<6;++strand) {
        const auto point=[&](unsigned section,float edge) {
            const auto t=section/44.f;
            const auto angle=t*1.35f*tau+tau*strand/6.f-seconds*.86f;
            const auto radius=7.f+t*(Course::whirlpool_radius-9.f)+edge;
            auto p=Course::whirlpool+Vec{radius*std::cos(angle),0,radius*std::sin(angle)};
            p.y=water.sample(p.x,p.z,seconds).height+.29f;
            return p;
        };
        for(unsigned i=0;i<44;++i) {
            const auto width=.36f+.57f*std::sin(i/44.f*tau*.5f);
            quad(out,point(i,-width),point(i,width),point(i+1,width),point(i+1,-width),
                tint(rgb(0xb4e9e4),.78f+.16f*noise(i+strand*13)));
        }
    }
}

void buoy(Mesh& out,Vec center,const WaveField& water,float seconds,unsigned index,bool active) {
    const auto wave=water.sample(center.x,center.z,seconds);
    center.y=wave.height-.18f;
    const auto color=index%2?rgb(0xf0cd40):rgb(0xf1685b);
    const auto sway=Vec{-wave.dx*.38f,0,-wave.dz*.38f};
    constexpr std::array<float,5> heights{0,.44f,1.15f,1.69f,2.10f};
    constexpr std::array<float,5> radii{.83f,1.17f,.68f,.47f,.06f};
    for(unsigned level=0;level+1<heights.size();++level)for(unsigned i=0;i<8;++i) {
        const auto tip=[&](unsigned j,unsigned layer) {
            const auto angle=tau*j/8;
            return center+Vec{radii[layer]*std::cos(angle),heights[layer],radii[layer]*std::sin(angle)}+sway*heights[layer];
        };
        const auto paint=level==1?rgb(0xf8f2d5):color;
        quad(out,tip(i,level),tip(i+1,level),tip(i+1,level+1),tip(i,level+1),
            tint(paint,(active?1.f:.74f)*(.77f+.06f*(i%4))),Material::flat,
            active?SurfaceFinish::illuminated_sign:SurfaceFinish::none);
    }
    if(active) {
        const auto foot=center+Vec{0,1.9f,0}+sway*1.9f;
        const auto top=foot+Vec{0,3.8f,0};
        box(out,foot-Vec{.085f,0,.085f},top+Vec{.085f,0,.085f},rgb(0xedefcc),rgb(0xfff3bf));
        const Vec tip{2.25f,-.37f,.55f+.37f*std::sin(seconds*4+center.x)};
        triangle(out,top,top-Vec{0,1.67f,0},top+tip,color,Material::flat,SurfaceFinish::illuminated_sign);
        triangle(out,top-Vec{0,.10f,0}+tip*.13f,top-Vec{0,1.43f,0}+tip*.13f,
            top-Vec{0,.10f,0}+tip*.30f,rgb(0xfff8d7));
    }
}

void water_start_finish(Mesh& out,const srf::watercraft::Gate& gate,const WaveField& water,float time,bool active) {
    const auto side=unit(cross(Vec{0,1,0},gate.direction));
    const Vec up{0,1,0};
    auto center=gate.center;
    center.y=water.sample(center.x,center.z,time).height*.31f;
    const auto width=gate.half_width*2;
    const auto half_height=gate.half_width*race_banner_art::coral_height/race_banner_art::width;
    const auto banner_height=4.5f+half_height;
    race_banner(out,center+up*banner_height,gate.direction,width,race_banner_art::Theme::coral);
    for(float sign:{-1.f,1.f}) {
        const auto foot=center+side*(sign*gate.half_width);
        const auto cap=foot+up*(banner_height+half_height+.4f);
        buoy(out,foot,water,time,1,active);
        box(out,foot-Vec{.16f,.1f,.16f},cap+Vec{.16f,0,.16f},rgb(0xdedbc3),rgb(0xffe6a3),Material::metal);
        const auto tail=cap+side*(sign*2.7f)+gate.direction*(.55f*std::sin(time*4.f+sign));
        quad(out,cap,tail,tail-up*.73f,cap-up*1.12f,rgb(0xffd75e),Material::flat,SurfaceFinish::illuminated_sign);
    }
}

void ramp(Mesh& out,const srf::watercraft::Ramp& ramp,const WaveField& water,float seconds) {
    const auto level=water.sample(ramp.approach.x,ramp.approach.z,seconds).height;
    const Vec side{ramp.direction.z,0,-ramp.direction.x};
    const auto at=[&](float x,float z,float y=0.f) {
        return ramp.approach+ramp.direction*z+side*x+Vec{0,level+ramp.height(z)+y,0};
    };
    const auto half=ramp.width*.5f;
    for(unsigned i=0;i<8;++i) {
        const float front=ramp.length*i/8.f,back=ramp.length*(i+1)/8.f;
        quad(out,at(-half,front),at(-half,back),at(half,back),at(half,front),rgb(i%2?0x42797b:0x50898a),Material::metal);
        for(float edge:{-half,half}) {
            const auto inner=edge*.85f;
            quad(out,at(edge,front,.025f),at(edge,back,.025f),at(inner,back,.025f),at(inner,front,.025f),
                rgb(i%2?0x21404a:0xffcb53),Material::flat,SurfaceFinish::illuminated_sign);
            quad(out,at(edge,front,-.55f),at(edge,back,-.55f),at(edge,back),at(edge,front),rgb(0xd96a41),Material::metal);
        }
    }
    for(float step:{.16f,.43f,.70f}) {
        const auto z=ramp.length*step;
        for(float sign:{-1.f,1.f})quad(out,at(0,z+1.40f,.043f),at(sign*half*.72f,z,.043f),
            at(sign*half*.72f,z+.47f,.043f),at(0,z+1.88f,.043f),rgb(0xffedb5),Material::flat,SurfaceFinish::illuminated_sign);
    }
    for(float sign:{-1.f,1.f}) {
        const auto edge=sign*(half+.08f);
        for(float z:{1.2f,ramp.length-1.6f}) {
            const auto base=at(edge,z);
            box(out,base-Vec{.12f,base.y-level+1.1f,.12f},base+Vec{.12f,.09f,.12f},rgb(0x633f3a),rgb(0xf6c759),Material::metal);
        }
    }
}

void fishing_boat(Mesh& out,const WaveField& water,float seconds) {
    using srf::watercraft::Course;
    auto center=Course::boat_center();
    center.y=.27f*water.sample(center.x,center.z,seconds).height;
    const auto direction=Course::ramps[0].direction;
    const Vec crosswise{direction.z,0,-direction.x};
    const auto at=[&](Vec p){return center+crosswise*p.x+direction*p.z+Vec{0,p.y,0};};
    const auto panel=[&](Vec a,Vec b,Vec c,Vec d,Color paint,Material material=Material::flat) {
        quad(out,at(a),at(b),at(c),at(d),paint,material);
    };
    const auto crate=[&](Vec lo,Vec hi,Color paint,Color top) {
        const auto a=lo,b=Vec{hi.x,lo.y,lo.z},c=Vec{hi.x,lo.y,hi.z},d=Vec{lo.x,lo.y,hi.z},up=Vec{0,hi.y-lo.y,0};
        panel(a,b,b+up,a+up,paint);panel(b,c,c+up,b+up,paint);panel(c,d,d+up,c+up,paint);panel(d,a,a+up,d+up,paint);
        panel(a+up,b+up,c+up,d+up,top);
    };
    constexpr std::array<Vec,6> edge{{{-12.5f,2.1f,0},{-8.6f,2.1f,-3.65f},{10.7f,2.1f,-3.65f},
        {11.7f,2.1f,2.75f},{8.9f,2.1f,3.55f},{-8.4f,2.1f,3.55f}}};
    for(unsigned i=0;i<edge.size();++i) {
        const auto a=edge[i],b=edge[(i+1)%edge.size()];
        const auto base=[](Vec p){return Vec{p.x*.91f,-.42f,p.z*.76f};};
        const auto stripe=[](Vec p){return Vec{p.x*.97f,1.04f,p.z*.94f};};
        panel(base(a),base(b),stripe(b),stripe(a),rgb(0x7d3e42),Material::metal);
        panel(stripe(a),stripe(b),b,a,rgb(0xe46c43),Material::metal);
        panel(a,b,b+Vec{0,.23f,0},a+Vec{0,.23f,0},rgb(0xffe6ba));
        triangle(out,at({0,2.10f,0}),at(a),at(b),rgb(0xcaac75),Material::sand);
    }
    crate({4.8f,2.11f,-2.14f},{9.2f,4.30f,2.04f},rgb(0xe3dbc1),rgb(0xffedbb));
    for(float z:{-2.15f,2.05f}) {
        for(float x:{5.16f,6.43f,7.70f})panel({x,3.10f,z},{x+1.04f,3.10f,z},
            {x+1.04f,3.96f,z},{x,3.96f,z},rgb(0x365568));
    }
    crate({4.49f,4.28f,-2.36f},{9.45f,4.51f,2.26f},rgb(0x325965),rgb(0x487984));
    crate({7.28f,4.5f,-.10f},{7.49f,6.06f,.11f},rgb(0xe6e5cb),rgb(0xffecc5));
    crate({-8.8f,2.12f,-1.7f},{-6.1f,2.68f,-.65f},rgb(0x8e855b),rgb(0xa6a273));
    crate({-7.9f,2.12f,.93f},{-6.42f,2.48f,1.93f},rgb(0x525d61),rgb(0x788087));
}

void dolphin(Mesh& out,const srf::watercraft::DolphinPose& pose,const WaveField& water,float seconds) {
    const auto nose=srf::flight::forward(pose.yaw,pose.pitch);
    const Vec side{std::cos(pose.yaw),0,-std::sin(pose.yaw)};
    const auto up=cross(nose,side);
    const auto at=[&](Vec p){return pose.position+side*p.x+up*p.y+nose*p.z;};
    const auto face=[&](Vec a,Vec b,Vec c,Color paint){triangle(out,at(a),at(b),at(c),paint);};
    struct Section { float center_y,z,width,height; };
    constexpr std::array<Section,6> body{{
        {-.04f,-2.03f,.11f,.12f},{0,-1.31f,.30f,.29f},{0,-.43f,.57f,.55f},
        {0,.48f,.52f,.53f},{-.06f,1.37f,.32f,.34f},{-.24f,1.95f,.149f,.11f}
    }};
    const auto rim=[](Section s,unsigned i) {
        const auto angle=tau*i/8;
        return Vec{s.width*std::cos(angle),s.center_y+s.height*std::sin(angle),s.z};
    };
    for(unsigned j=0;j+1<body.size();++j)for(unsigned i=0;i<8;++i) {
        const auto paint=tint(i<4?rgb(0x518096):rgb(0xb8d3d5),.82f+.15f*std::sin(tau*(i+.5f)/8));
        quad(out,at(rim(body[j],i)),at(rim(body[j],i+1)),at(rim(body[j+1],i+1)),at(rim(body[j+1],i)),paint);
    }
    for(unsigned i=0;i<8;++i)
        face(rim(body.back(),i),rim(body.back(),i+1),{0,-.25f,2.10f},rgb(0x8eafb8));
    const auto tail=.13f*std::sin(seconds*17);
    for(float sign:{-1.f,1.f}) {
        face({0,tail,-1.90f},{sign*1.03f,tail-.08f,-2.55f},{sign*.25f,tail,-2.39f},rgb(0x43718b));
        face({sign*.36f,-.19f,.46f},{sign*.97f,-.54f,-.54f},{sign*.39f,-.39f,-.27f},rgb(0x47768b));
        face({sign*.31f,.032f,1.32f},{sign*.35f,.036f,1.16f},{sign*.34f,.13f,1.21f},rgb(0x1c3e50));
    }
    face({0,.51f,.20f},{0,1.20f,-.60f},{0,.43f,-1.06f},rgb(0x366680));
    if(pose.spray>0)for(unsigned i=0;i<12;++i) {
        const auto theta=tau*i/12;
        const Vec away{std::cos(theta),0,std::sin(theta)};
        auto base=pose.position+away*(.7f+1.08f*(1-pose.spray));
        base.y=water.sample(base.x,base.z,seconds).height+.09f;
        const auto tangent=Vec{away.z,0,-away.x};
        triangle(out,base,base+tangent*.17f,base+away*(.24f+.35f*noise(i))+Vec{0,.84f*pose.spray*noise(i+12),0},rgb(0xc9f0e9));
    }
}

void dive_wake(Mesh& out,const srf::watercraft::Ski& ski,const WaveField& water,float seconds) {
    const auto along=srf::flight::forward(ski.yaw,0);
    const Vec crosswise{along.z,0,-along.x};
    for(unsigned i=0;i<16;++i) {
        const auto age=std::fmod(seconds*2.7f+i/16.f,1.f);
        auto p=ski.position-along*(.4f+age*7.f)+crosswise*((noise(51+i)-.5f)*(.9f+age*2.3f));
        p.y=water.sample(p.x,p.z,seconds).height+.10f;
        const auto radius=.045f+age*.12f;
        const auto paint=blend(rgb(0xc9f0e9),rgb(0x5193a2),age);
        quad(out,p-along*radius,p-crosswise*radius,p+along*radius,p+crosswise*radius,paint,Material::flat);
    }
}

void ski_model(Mesh& out,const srf::watercraft::Ski& ski,srf::watercraft::Model model,unsigned seat,
               const srf::watercraft::Run* run=nullptr) {
    const auto stunt=run?run->trick_pose():srf::watercraft::TrickPose{};
    const bool stand=model==srf::watercraft::Model::switchback;
    constexpr std::array hull_colors{0x1aaba9u,0xe68c37u,0xd66a81u,0x697fdbu};
    constexpr std::array vest_colors{0xf58848u,0x8fe6d0u,0xffd669u,0xc0e56fu};
    const auto paint=hull_colors[seat%hull_colors.size()];
    const auto vest=vest_colors[seat%vest_colors.size()];
    const bool mounted=!run || !run->swim_ticks();
    const auto nose=srf::flight::forward(ski.yaw,ski.pitch+stunt.pitch);
    const Vec side{std::cos(ski.yaw),0,-std::sin(ski.yaw)};
    const auto roll=ski.roll+stunt.roll;
    const auto right=side*std::cos(roll)+cross(nose,side)*std::sin(roll);
    const auto up=cross(nose,right);
    const auto body=[&](Vec p){return ski.position+right*p.x+up*(p.y+.13f)+nose*p.z;};
    const auto face=[&](Vec a,Vec b,Vec c,unsigned color){triangle(out,body(a),body(b),body(c),rgb(color));};
    const auto panel=[&](Vec a,Vec b,Vec c,Vec d,unsigned color){quad(out,body(a),body(b),body(c),body(d),rgb(color));};
    const auto pose=run?run->handstand_pose():0.f;
    const auto punch=run?run->punch_pose():0.f;
    const auto punching_hand=[&](Vec hand,Vec shoulder,float side) {
        const auto reach=std::max(0.f,punch*side);
        const auto extended=shoulder+Vec{side*.75f,-.04f,.04f};
        return hand+(extended-hand)*reach;
    };
    const auto angle=2.54f*pose*pose*(3-2*pose);
    const auto c=std::cos(angle),s=std::sin(angle);
    const auto balance=[&](Vec joint,Vec grip) {
        if(!run || !pose)return joint;
        const auto p=joint-grip;
        const auto raised=c*p.y-s*p.z;
        return grip+Vec{p.x-.32f*run->handstand_lean()*raised,raised,s*p.y+c*p.z};
    };
    const auto solid=[&](Vec lower,Vec upper,float lower_width,float upper_width,float depth,unsigned color) {
        const auto axis=unit(upper-lower);
        const auto reference=std::abs(axis.x)<.92f?Vec{1,0,0}:Vec{0,1,0};
        const auto across=unit(reference-axis*dot(reference,axis));
        const auto forward=cross(across,axis)*depth;
        const auto a=across*lower_width,b=across*upper_width;
        const std::array base{lower-a-forward,lower+a-forward,lower+a+forward,lower-a+forward};
        const std::array top{upper-b-forward,upper+b-forward,upper+b+forward,upper-b+forward};
        for(unsigned i=0;i<4;++i) {
            const auto next=(i+1)%4;
            const auto shade=tint(rgb(color),i%2?.83f:1.f);
            quad(out,body(base[i]),body(base[next]),body(top[next]),body(top[i]),shade);
        }
        panel(base[3],base[2],base[1],base[0],color);
        panel(top[0],top[1],top[2],top[3],color);
    };
    const auto kick=[&](float sign) {
        if(!run)return Vec{};
        const auto strength=std::sqrt(run->handstand_wobble()*.9f);
        const auto phase=run->seconds()*29.f+sign*1.35f;
        return Vec{sign*(.09f+.23f*std::sin(phase)),.07f*std::cos(phase),.34f*std::cos(phase)}*strength;
    };
    const auto boot=[&](Vec foot) {
        solid(foot-Vec{0,.10f,.12f},foot+Vec{0,.07f,.06f},.12f,.12f,.14f,0x263957);
        solid(foot+Vec{0,-.116f,.14f},foot+Vec{0,-.069f,.14f},.121f,.117f,.115f,0xb0c3c0);
    };
    const auto pump=[&](float z,float y,float radius) {
        const auto point=[&](unsigned i,float r,float depth) {
            const auto theta=tau*i/8.f;
            return Vec{r*std::cos(theta),y+r*std::sin(theta),z+depth};
        };
        for(unsigned i=0;i<8;++i) {
            panel(point(i,radius,0),point(i+1,radius,0),point(i+1,radius*.68f,-.09f),
                  point(i,radius*.68f,-.09f),i%3?0xaac6cd:0x507482);
            face(point(i+1,radius*.68f,-.09f),point(i,radius*.68f,-.09f),{0,y,z-.073f},0x18253b);
        }
    };
    if(stand) {
        constexpr Vec bow{0,.32f,1.66f},keel{0,-.27f,-.21f};
        const auto forward_lean=std::max(stunt.crouch,-ski.trim);
        const auto stationary=1-std::min(1.f,std::hypot(ski.velocity.x,ski.velocity.z)/5.f);
        const auto pole_angle=std::max(.45f-.42f*ski.trim+.57f*forward_lean*stationary,.45f+.83f*stunt.crouch);
        const Vec hinge{0,.55f,.81f};
        const auto bar=hinge+Vec{0,1.23f*std::cos(pole_angle),-1.23f*std::sin(pole_angle)};
        const Vec hip{0,1.31f-.39f*forward_lean-.18f*stunt.crouch,-.74f+.22f*forward_lean};
        const auto shoulders=hip+Vec{0,.50f-.04f*forward_lean,.23f+.16f*forward_lean};
        const auto rider=[&](Vec p){return balance(p,bar);};
        const auto rider_panel=[&](Vec a,Vec b,Vec c,Vec d,unsigned color) {
            panel(rider(a),rider(b),rider(c),rider(d),color);
        };
        for(float sign:{-1.f,1.f}) {
            const Vec rail{sign*.51f,.22f,.28f},tail{sign*.43f,.20f,-1.28f},tray{sign*.30f,.27f,-1.15f};
            const auto sidestep=Vec{sign*.34f,.23f,-.48f};
            face(bow,rail,hinge,0xffeed3);
            panel(rail,tail,tray,hinge,paint);
            panel(bow,keel,tail,rail,0x263957);
            panel(rail,tail,tail+Vec{0,.09f,0},rail+Vec{0,.09f,0},0xffd672);
            panel({sign*.49f,.31f,.22f},{sign*.43f,.30f,-1.16f},
                  {sign*.39f,.245f,-1.15f},{sign*.44f,.24f,.27f},0xe7eecc);
            if(!mounted)continue;
            const auto shoulder=shoulders+Vec{sign*.26f,0,0};
            const auto hand=punching_hand(bar+Vec{sign*.34f,0,0},shoulder,sign);
            const auto flick=kick(sign);
            const auto knee=rider(hip+Vec{sign*.22f,-.47f,.17f+.13f*forward_lean})+flick*.4f;
            const auto foot=rider(sidestep)+flick;
            const auto elbow=(hand+shoulder)*.5f+Vec{sign*.12f,-.12f,-.07f}*((1-pose)*(1-std::max(0.f,punch*sign)));
            solid(foot,knee,.085f,.109f,.092f,0x243b52);
            solid(knee,rider(hip+Vec{sign*.16f,0,0}),.109f,.133f,.110f,0x406879);
            const auto wrist=hand+(elbow-hand)*.25f;
            solid(rider(hand),rider(wrist),.085f,.08f,.082f,0xd1dad2);
            solid(rider(wrist),rider(elbow),.074f,.086f,.068f,0xe9a475);
            solid(rider(elbow),rider(shoulder),.086f,.11f,.083f,0xf3bd93);
            boot(foot);
        }
        panel({-.31f,.29f,-1.18f},{.31f,.29f,-1.18f},{.28f,.29f,.09f},{-.28f,.29f,.09f},0x293950);
        for(float z:{-.94f,-.72f,-.50f,-.28f})
            panel({-.25f,.31f,z},{.25f,.31f,z},{.248f,.31f,z+.038f},{-.248f,.31f,z+.038f},0x4c6177);
        const Vec cowling{0,.68f,.84f};
        face({-.19f,.60f,1.08f},cowling,{0,.36f,1.59f},0xe0f3cb);
        face(cowling,{.19f,.60f,1.08f},{0,.36f,1.59f},0xf6f5da);
        panel({-.32f,.31f,.48f},{-.35f,.31f,.93f},{-.19f,.60f,1.08f},cowling,paint);
        panel(cowling,{.19f,.60f,1.08f},{.35f,.31f,.93f},{.32f,.31f,.48f},paint);
        panel({-.43f,.20f,-1.28f},{.43f,.20f,-1.28f},{.28f,.06f,-1.29f},{-.28f,.06f,-1.29f},paint);
        solid(hinge,bar,.09f,.065f,.08f,0xb6d2cc);
        solid(bar+Vec{0,-.045f,0},bar+Vec{0,.055f,0},.43f,.4f,.065f,0x233145);
        panel({-.26f,.19f,-1.292f},{.26f,.19f,-1.292f},{.19f,.032f,-1.31f},{-.19f,.032f,-1.31f},0x243b52);
        pump(-1.32f,.106f,.105f);
        if(!mounted)return;
        solid(rider(hip),rider(shoulders),.22f,.285f,.145f,vest);
        const auto shade=shoulders+Vec{0,-.17f,-.163f};
        rider_panel(shade-Vec{.218f,.03f,0},shade+Vec{.218f,-.03f,0},
                    shade+Vec{.218f,.027f,0},shade-Vec{.218f,-.084f,0},0xffefb7);
        const auto head=shoulders+Vec{0,.26f,.08f};
        const auto helmet=[&](unsigned j,float radius,float y) {
            const auto theta=tau*j/8;
            return head+Vec{radius*std::cos(theta),y,radius*std::sin(theta)};
        };
        for(unsigned j=0;j<8;++j) {
            rider_panel(helmet(j,.17f,-.20f),helmet(j+1,.17f,-.20f),helmet(j+1,.25f,.01f),helmet(j,.25f,.01f),j>0 && j<4?0x183754:0x293853);
            rider_panel(helmet(j,.25f,.01f),helmet(j+1,.25f,.01f),helmet(j+1,.17f,.21f),helmet(j,.17f,.21f),j==5?0xf67448:0xfff1d7);
            face(rider(helmet(j,.17f,.21f)),rider(helmet(j+1,.17f,.21f)),rider(head+Vec{0,.28f,0}),0xfff8e5);
        }
        return;
    }
    const auto tuck=[&](Vec p) {
        const auto upper=std::clamp((p.y-.27f)/1.44f,0.f,1.f)*stunt.crouch;
        return balance(p+Vec{0,-.52f*upper,.33f*upper},{0,1.15f,.67f});
    };
    constexpr Vec bow{0,.26f,1.94f},deck{0,.58f,.77f},tail{0,.32f,-1.50f},keel{0,-.37f,-.09f};
    for(float side:{-1.f,1.f}) {
        const Vec fore{side*.51f,.19f,.86f},beam{side*.80f,.15f,-.28f},aft{side*.66f,.22f,-1.42f};
        panel(bow,fore,beam,deck,paint);panel(deck,beam,aft,tail,paint);
        face(bow,keel,fore,0x28314b);panel(fore,keel,aft,beam,0xf5c862);face(aft,keel,tail,0x2d3e51);
        panel(fore,beam,beam+Vec{0,.09f,0},fore+Vec{0,.10f,0},0xc5f3d9);
        panel(beam, aft, aft+Vec{0,.10f,0}, beam+Vec{0,.10f,0},0xf3cb59);
        panel({side*.73f,.25f,-.31f},{side*.61f,.30f,-1.37f},
              {side*.54f,.325f,-1.36f},{side*.64f,.275f,-.32f},0xecf5e1);
        panel({side*.73f,.27f,.13f},{side*.73f,.26f,-.28f},
              {side*.49f,.41f,-.17f},{side*.41f,.49f,.46f},paint);
        panel({side*.54f,.385f,.39f},{side*.59f,.36f,.25f},
              {side*.65f,.325f,.13f},{side*.64f,.334f,.26f},0x174459);
        panel({side*.06f,.19f,-1.24f},{side*.46f,.10f,-1.22f},{side*.37f,.30f,.14f},{0,.32f,.22f},0x263957);
        if(!mounted)continue;
        const Vec shoulder{side*.28f,1.52f,.01f};
        const auto hand=punching_hand({side*.39f,1.15f,.67f},shoulder,side);
        const auto elbow=Vec{side*.39f,1.24f,.28f}+((hand+shoulder)*.5f-Vec{side*.39f,1.24f,.28f})*std::max(0.f,punch*side);
        const auto flick=kick(side);
        const auto knee=tuck({side*.46f,.68f,.05f})+flick*.42f;
        const auto foot=tuck({side*.44f,.24f,-.21f})+flick;
        const auto wrist=hand+(tuck(elbow)-hand)*.24f;
        solid(hand,wrist,.086f,.081f,.08f,0xd1dad2);
        solid(wrist,tuck(elbow),.075f,.083f,.07f,0xe59369);
        solid(tuck(elbow),tuck(shoulder),.083f,.109f,.09f,0xfea578);
        solid(foot,knee,.087f,.12f,.104f,0x324760);
        solid(knee,tuck({side*.18f,1.04f,-.48f}),.12f,.15f,.112f,0x3e607b);
        boot(foot);
    }
    panel({-.66f,.22f,-1.42f},{.66f,.22f,-1.42f},{.49f,.07f,-1.49f},{-.49f,.07f,-1.49f},0x263957);
    panel({-.29f,.33f,-1.53f},{.29f,.33f,-1.53f},{.29f,.15f,-1.53f},{-.29f,.15f,-1.53f},0xe4c76d);
    pump(-1.55f,.216f,.141f);
    panel({-.41f,1.13f,.64f},{.41f,1.13f,.64f},{.27f,1.18f,.64f},{-.27f,1.18f,.64f},0x29354a);
    panel({-.10f,.43f,.74f},{.10f,.43f,.74f},{.09f,1.17f,.67f},{-.09f,1.17f,.67f},0x224154);
    const auto saddle=[&](float z,float bottom,float top,float width) {
        return std::array{Vec{-width,bottom,z},Vec{width,bottom,z},
            Vec{width,top-.10f,z},Vec{width*.75f,top,z},Vec{-width*.75f,top,z},Vec{-width,top-.10f,z}};
    };
    const std::array seats{saddle(-1.06f,.34f,.59f,.33f),saddle(-.72f,.35f,.83f,.41f),
                            saddle(-.24f,.43f,.83f,.35f),saddle(.40f,.54f,.75f,.22f)};
    for(unsigned section=1;section<seats.size();++section)for(unsigned edge=0;edge<6;++edge) {
        const unsigned next=(edge+1)%6;
        panel(seats[section-1][edge],seats[section][edge],seats[section][next],seats[section-1][next],
              edge==3?0x405775:0x273b54);
    }
    panel(seats.front()[0],seats.front()[1],seats.front()[3],seats.front()[4],0x293d54);
    panel({-.24f,1.06f,.61f},{.24f,1.06f,.61f},{.19f,.76f,.83f},{-.19f,.76f,.83f},paint);
    panel({-.13f,1.065f,.614f},{.13f,1.065f,.614f},{.115f,.97f,.69f},{-.115f,.97f,.69f},0x192a3c);
    if(!mounted)return;
    solid(tuck({0,1.04f,-.35f}),tuck({0,1.55f,.01f}),.22f,.285f,.16f,vest);
    panel(tuck({-.22f,1.36f,-.345f}),tuck({.22f,1.31f,-.374f}),
          tuck({.22f,1.37f,-.336f}),tuck({-.22f,1.43f,-.295f}),0xffefb7);
    for(unsigned i=0;i<8;++i) {
        const auto edge=[&](unsigned j,float radius,float y) {
            const auto theta=tau*j/8;
            return tuck({radius*std::cos(theta),y,.19f+radius*std::sin(theta)});
        };
        panel(edge(i,.18f,1.60f),edge(i+1,.18f,1.60f),edge(i+1,.27f,1.83f),edge(i,.27f,1.83f),i>0 && i<4?0x183754:0x344557);
        panel(edge(i,.27f,1.83f),edge(i+1,.27f,1.83f),edge(i+1,.19f,2.04f),edge(i,.19f,2.04f),i==5?0xf67448:0xfff2d5);
        face(edge(i,.19f,2.04f),edge(i+1,.19f,2.04f),tuck({0,2.13f,.19f}),0xfff8e5);
    }
}

void ski_model(Mesh& out,const srf::watercraft::Run& run,unsigned seat) {
    ski_model(out,run.ski(),run.model(),seat,&run);
}
void swimmer(Mesh& out,const srf::watercraft::Run& run,unsigned seat) {
    constexpr std::array vests{0xf58848u,0x8fe6d0u,0xffd669u,0xc0e56fu};
    const auto nose=srf::flight::forward(run.swim_yaw(),0);
    const Vec side{nose.z,0,-nose.x};
    const auto place=[&](float x,float y,float z){return run.swimmer()+side*x+Vec{0,y,0}+nose*z;};
    stone(out,place(0,.35f,.48f),{.27f,.27f,.28f},rgb(0xffefd7));
    quad(out,place(-.35f,.15f,.23f),place(.35f,.15f,.23f),place(.27f,.12f,-.79f),place(-.27f,.12f,-.79f),
        rgb(vests[seat%vests.size()]));
    for(float sign:{-1.f,1.f}) {
        const auto stroke=std::sin(run.seconds()*8.5f)*sign;
        quad(out,place(sign*.29f,.19f,.17f),place(sign*.79f,.24f+stroke*.10f,.28f+stroke*.61f),
            place(sign*.87f,.11f,.12f+stroke*.61f),place(sign*.31f,.10f,-.06f),rgb(0xffb98a));
    }
    if(run.swim_ticks()<63) {
        const auto age=float(run.swim_ticks())/63.f;
        const auto center=(run.swimmer()+run.ski().position)*.5f;
        for(unsigned i=0;i<14;++i) {
            const auto angle=tau*i/14.f;
            const Vec ray{std::cos(angle),0,std::sin(angle)},crosswise{-ray.z,0,ray.x};
            const auto rim=center+ray*(.8f+4.4f*age);
            const auto peak=Vec{0,2.1f*std::sin((age+.07f)*tau*.5f)*(1-age),0};
            triangle(out,rim-crosswise*.26f,rim+crosswise*.26f,rim+ray*.8f+peak,rgb(0xbde9f0));
        }
    }
}

void foam(Mesh& out,const srf::watercraft::Run& run,const WaveField& water,float seconds) {
    const auto foam_height=[&](Vec p){p.y=water.sample(p.x,p.z,seconds).height+.14f;return p;};
    for(const auto& sample:run.wake()) {
        if(!sample.tick || run.scene_ticks()-sample.tick>160)continue;
        const auto age=float(run.scene_ticks()-sample.tick)/160;
        const auto back=cross(Vec{0,1,0},sample.side);
        const auto shade=blend(rgb(0xbee8e0),rgb(0x5698a6),age);
        for(float sign:{-1.f,1.f}) {
            const auto outward=sample.side*sign;
            for(unsigned fleck=0;fleck<4;++fleck) {
                const auto n=noise(sample.tick*4+fleck+unsigned(sign>0)*79);
                const auto edge=sample.position+outward*(.42f+age*2.7f+.55f*n)+back*(fleck*.7f);
                triangle(out,foam_height(edge),foam_height(edge+outward*(.13f+.25f*n)),
                    foam_height(edge+back*(.42f+.66f*n)+outward*.3f),shade);
                if(age<.13f)triangle(out,foam_height(edge),foam_height(edge+back*.26f),
                    foam_height(edge+back*.3f+outward*.35f)+Vec{0,.28f*n,0},rgb(0xd0f5e9));
            }
        }
    }
}
}
}
