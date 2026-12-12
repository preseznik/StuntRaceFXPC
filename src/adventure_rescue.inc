// The winch and the suspended car use the same interpolated flight path.
std::span<const GpuVertex> with_rescue(std::size_t base,const adv::Rescue& rescue,
                                      double fraction,RenderVehicle& car){
    vertices.resize(base);
    const auto pose=rescue.pose(fraction);
    const auto p=pose.heli;
    const double y=pose.belly,t=rescue.tick+fraction;
    const std::array<float,3> delta{float(pose.car.x-origin.x)-car.position[0],
        float(pose.car_y-datum)-car.position[1],float(pose.car.z-origin.z)-car.position[2]};
    const auto move=[&](auto& q){for(int i=0;i<3;++i)q[i]+=delta[i];};
    move(car.position);
    for(auto& sprite:car.sprites)move(sprite.position);
    constexpr unsigned orange=0xff5f28,cream=0xfff1cd,navy=0x21384a,glass=0x397692,yellow=0xffca42;
    const auto at=[&](double x,double h,double z){return Corner{p+Point{x,z},y-h};};
    const auto part=[&](double x,double h,double z,double w,double l,double height,unsigned color){
        box(p+Point{x,z},y-h,w,l,height,color,mix(color,cream,.24),false);
    };
    // Tapered fuselage, glazed nose and a white rescue cross on both doors.
    part(-18,0,0,200,109,119,orange);
    part(-68,119,0,122,100,72,orange);
    part(93,116,0,61,103,73,glass);
    for(int side:{-1,1}){
        const double z=side*108.;
        quad(at(153,189,z*.93),at(154,89,z),at(252,82,z*.70),at(184,168,z*.84),glass);
        quad(at(182,0,z),at(182,98,z),at(252,82,z*.70),at(233,27,z*.67),orange);
        part(-83,84,z,53,4,19,cream);part(-83,44,z,14,5,96,cream);
        part(59,49,z,86,3,12,cream);
        for(int i:{-1,1})part(i*117,-47,side*86.,7,7,51,navy);
        part(0,-57,side*86.,185,10,14,navy);
    }
    quad(at(153,189,-100),at(153,189,100),at(184,168,91),at(184,168,-91),cream);
    quad(at(184,168,-91),at(184,168,91),at(252,82,76),at(252,82,-76),glass);
    quad(at(252,82,-76),at(252,82,76),at(233,27,72),at(233,27,-72),orange);
    part(-345,81,0,169,24,44,orange);
    part(-483,78,0,29,19,139,orange);part(-483,183,0,31,21,19,cream);
    part(0,190,0,66,58,31,cream);part(0,221,0,11,11,45,navy);
    for(int i=0;i<4;++i){
        const auto blade=[&](double r,double w,bool tail){
            const double a=t*(tail?1.26:.61)+i*1.570796327;
            const double x=r*std::cos(a)-w*std::sin(a),z=r*std::sin(a)+w*std::cos(a);
            return tail?at(-483+x,157+z,-27):at(x,265,z);
        };
        for(bool tail:{false,true}){
            const double span=tail?93:420,width=tail?9:16;
            const auto strip=[&](double a,double b,unsigned color){
                quad(blade(a,-width,tail),blade(b,-width,tail),blade(b,width,tail),blade(a,width,tail),color);
            };
            strip(0,span*.87,navy);strip(span*.87,span,yellow);
        }
    }
    // Present the broad side to the river camera. Rotate both rotor assemblies
    // around the winch so the cable stays directly over the roof.
    const float cx=float((p.x-origin.x)/island_render_radius),cz=float((p.z-origin.z)/island_render_radius);
    for(auto& v:std::span(vertices).subspan(base)){
        const float x=v.x-cx,z=v.z-cz;
        v.x=cx+.6f*x-.8f*z;v.z=cz+.8f*x+.6f*z;
    }
    if(pose.cable>0){
        part(0,-pose.cable,0,5,5,pose.cable,navy);
        part(0,-pose.cable-7,0,17,14,24,yellow);
    }
    if(t<30)for(int i=0;i<18;++i){
        const double angle=i*.349066;
        const double r=145.+std::fmod(t*14+i*51,310.);
        const auto wake=[&](double a,double d){
            return Corner{rescue.splash+Point{std::sin(a),std::cos(a)}*d,rescue.water-14.};
        };
        tri(wake(angle,r),wake(angle+.27,r),wake(angle+.12,r+34),i%2?0xa4e7ea:cream);
    }
    return vertices;
}
static void rescue_camera(const Renderer& renderer,const RenderVehicle& car){
    const auto target=renderer.normalize_world({car.position[0],car.position[1]-390.f,car.position[2]});
    controls.target_x=target[0];controls.target_y=target[1];controls.target_z=target[2];
    controls.pitch=-.45f;controls.yaw=-1.92f;controls.distance=renderer.normalized_distance(2100.f);controls.zoom=1.85f;
}
