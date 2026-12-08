namespace {
namespace watercraft_art {
using namespace flight_art;
using srf::watercraft::land_height;
using srf::watercraft::WaveField;

Color blend(Color a,Color b,float t) {
    return {std::lerp(a.r,b.r,t),std::lerp(a.g,b.g,t),std::lerp(a.b,b.b,t)};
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

void ski_model(Mesh& out,const srf::watercraft::Run& run,unsigned seat) {
    const auto& ski=run.ski();
    const auto stunt=run.trick_pose();
    const bool stand=run.model()==srf::watercraft::Model::switchback;
    constexpr std::array hull_colors{0x1aaba9u,0xe68c37u,0xd66a81u,0x697fdbu};
    constexpr std::array vest_colors{0xf58848u,0x8fe6d0u,0xffd669u,0xc0e56fu};
    const auto paint=hull_colors[seat%hull_colors.size()];
    const auto vest=vest_colors[seat%vest_colors.size()];
    const auto nose=srf::flight::forward(ski.yaw,ski.pitch+stunt.pitch);
    const Vec side{std::cos(ski.yaw),0,-std::sin(ski.yaw)};
    const auto roll=ski.roll+stunt.roll;
    const auto right=side*std::cos(roll)+cross(nose,side)*std::sin(roll);
    const auto up=cross(nose,right);
    const auto body=[&](Vec p){return ski.position+right*p.x+up*(p.y+.13f)+nose*p.z;};
    const auto face=[&](Vec a,Vec b,Vec c,unsigned color){triangle(out,body(a),body(b),body(c),rgb(color));};
    const auto panel=[&](Vec a,Vec b,Vec c,Vec d,unsigned color){quad(out,body(a),body(b),body(c),body(d),rgb(color));};
    if(stand) {
        constexpr Vec bow{0,.32f,1.66f},keel{0,-.27f,-.21f};
        const auto forward_lean=std::max(stunt.crouch,-ski.trim);
        const auto stationary=1-std::min(1.f,std::hypot(ski.velocity.x,ski.velocity.z)/5.f);
        const auto pole_angle=std::max(.45f-.42f*ski.trim+.57f*forward_lean*stationary,.45f+.83f*stunt.crouch);
        const Vec hinge{0,.55f,.81f};
        const auto bar=hinge+Vec{0,1.23f*std::cos(pole_angle),-1.23f*std::sin(pole_angle)};
        const Vec hip{0,1.31f-.39f*forward_lean-.18f*stunt.crouch,-.74f+.22f*forward_lean};
        const auto shoulders=hip+Vec{0,.50f-.04f*forward_lean,.23f+.16f*forward_lean};
        for(float sign:{-1.f,1.f}) {
            const Vec rail{sign*.51f,.22f,.28f},tail{sign*.43f,.20f,-1.28f},tray{sign*.30f,.27f,-1.15f};
            const auto sidestep=Vec{sign*.34f,.23f,-.48f};
            face(bow,rail,hinge,0xffeed3);
            panel(rail,tail,tray,hinge,paint);
            panel(bow,keel,tail,rail,0x263957);
            panel(rail,tail,tail+Vec{0,.09f,0},rail+Vec{0,.09f,0},0xffd672);
            const auto hand=bar+Vec{sign*.34f,0,0};
            const auto shoulder=shoulders+Vec{sign*.26f,0,0};
            const auto knee=hip+Vec{sign*.22f,-.47f,.17f+.13f*forward_lean};
            panel(sidestep-Vec{.075f,0,0},sidestep+Vec{.075f,0,0},knee+Vec{.09f,0,0},knee-Vec{.09f,0,0},0x243b52);
            panel(knee-Vec{.09f,0,0},knee+Vec{.09f,0,0},hip+Vec{sign*.18f+.13f,0,0},hip+Vec{sign*.18f-.13f,0,0},0x406879);
            panel(hand-Vec{.07f,0,0},hand+Vec{.07f,0,0},shoulder+Vec{.10f,0,0},shoulder-Vec{.10f,0,0},0xf3bd93);
        }
        panel({-.30f,.27f,-1.15f},{.30f,.27f,-1.15f},{.29f,.27f,.0f},{-.29f,.27f,.0f},0x343e50);
        panel({-.43f,.20f,-1.28f},{.43f,.20f,-1.28f},{.28f,.06f,-1.29f},{-.28f,.06f,-1.29f},paint);
        const Vec shaft{.09f,0,0};
        panel(hinge-shaft,hinge+shaft,bar+shaft*.69f,bar-shaft*.69f,0xb6d2cc);
        panel(bar-Vec{.43f,0,0},bar+Vec{.43f,0,0},bar+Vec{.43f,.075f,0},bar+Vec{-.43f,.075f,0},0x233145);
        panel(hip-Vec{.23f,0,0},hip+Vec{.23f,0,0},shoulders+Vec{.29f,0,0},shoulders-Vec{.29f,0,0},vest);
        const auto head=shoulders+Vec{0,.26f,.08f};
        const auto helmet=[&](unsigned j,float radius,float y) {
            const auto theta=tau*j/8;
            return head+Vec{radius*std::cos(theta),y,radius*std::sin(theta)};
        };
        for(unsigned j=0;j<8;++j) {
            panel(helmet(j,.17f,-.20f),helmet(j+1,.17f,-.20f),helmet(j+1,.25f,.01f),helmet(j,.25f,.01f),0x293853);
            panel(helmet(j,.25f,.01f),helmet(j+1,.25f,.01f),helmet(j+1,.17f,.21f),helmet(j,.17f,.21f),0xfff1d7);
            face(helmet(j,.17f,.21f),helmet(j+1,.17f,.21f),head+Vec{0,.28f,0},0xfff8e5);
        }
        return;
    }
    const auto tuck=[&](Vec p) {
        const auto upper=std::clamp((p.y-.27f)/1.44f,0.f,1.f)*stunt.crouch;
        return p+Vec{0,-.52f*upper,.33f*upper};
    };
    const auto rider_panel=[&](Vec a,Vec b,Vec c,Vec d,unsigned color){panel(tuck(a),tuck(b),tuck(c),tuck(d),color);};
    constexpr Vec bow{0,.26f,1.94f},deck{0,.58f,.77f},tail{0,.32f,-1.50f},keel{0,-.37f,-.09f};
    for(float side:{-1.f,1.f}) {
        const Vec fore{side*.51f,.19f,.86f},beam{side*.80f,.15f,-.28f},aft{side*.66f,.22f,-1.42f};
        panel(bow,fore,beam,deck,paint);panel(deck,beam,aft,tail,paint);
        face(bow,keel,fore,0x28314b);panel(fore,keel,aft,beam,0xf5c862);face(aft,keel,tail,0x2d3e51);
        panel(fore,beam,beam+Vec{0,.09f,0},fore+Vec{0,.10f,0},0xc5f3d9);
        panel(beam, aft, aft+Vec{0,.10f,0}, beam+Vec{0,.10f,0},0xf3cb59);
        panel({side*.06f,.19f,-1.24f},{side*.46f,.10f,-1.22f},{side*.37f,.30f,.14f},{0,.32f,.22f},0x263957);
        const Vec hand{side*.39f,1.15f,.67f},shoulder{side*.28f,1.52f,.01f};
        panel(hand+Vec{-.09f,0,0},hand+Vec{.09f,0,0},tuck(shoulder+Vec{.13f,0,0}),tuck(shoulder+Vec{-.13f,0,0}),0xfe9b67);
        rider_panel({side*.13f,1.18f,-.43f},{side*.29f,1.12f,-.46f},{side*.54f,.23f,-.22f},{side*.33f,.21f,-.19f},0x384759);
    }
    panel({-.66f,.22f,-1.42f},{.66f,.22f,-1.42f},{.49f,.07f,-1.49f},{-.49f,.07f,-1.49f},0x263957);
    panel({-.29f,.33f,-1.53f},{.29f,.33f,-1.53f},{.29f,.15f,-1.53f},{-.29f,.15f,-1.53f},0xe4c76d);
    panel({-.23f,.27f,-1.54f},{.23f,.27f,-1.54f},{.23f,.19f,-1.54f},{-.23f,.19f,-1.54f},0x315164);
    panel({-.41f,1.13f,.64f},{.41f,1.13f,.64f},{.27f,1.18f,.64f},{-.27f,1.18f,.64f},0x29354a);
    panel({-.10f,.43f,.74f},{.10f,.43f,.74f},{.09f,1.17f,.67f},{-.09f,1.17f,.67f},0x224154);
    rider_panel({-.23f,1.04f,-.48f},{.23f,1.04f,-.48f},{.30f,1.56f,-.12f},{-.30f,1.56f,-.12f},vest);
    rider_panel({-.30f,1.56f,-.12f},{.30f,1.56f,-.12f},{.27f,1.53f,.25f},{-.27f,1.53f,.25f},0xf7a14d);
    for(unsigned i=0;i<8;++i) {
        const auto edge=[&](unsigned j,float radius,float y) {
            const auto theta=tau*j/8;
            return tuck({radius*std::cos(theta),y,.19f+radius*std::sin(theta)});
        };
        panel(edge(i,.18f,1.60f),edge(i+1,.18f,1.60f),edge(i+1,.27f,1.83f),edge(i,.27f,1.83f),0x344557);
        panel(edge(i,.27f,1.83f),edge(i+1,.27f,1.83f),edge(i+1,.19f,2.04f),edge(i,.19f,2.04f),0xfff2d5);
        face(edge(i,.19f,2.04f),edge(i+1,.19f,2.04f),tuck({0,2.13f,.19f}),0xfff8e5);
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
