#define wmain preview_application_entry
#include "../src/preview.cpp"
#undef wmain

namespace {
void require(bool ok,const std::string& message) {
    if(!ok)throw std::runtime_error(message);
}
RoadTriangle plane(float height,float grade=0) {
    return {{{-500,height-500*grade,-500},{500,height+500*grade,-500},{0,height,500}}};
}
RenderVehicle wheel_at(float y) {
    RenderVehicle car;
    car.player=true;
    car.position={0,y-50,0};
    RenderSprite tire;
    tire.position={0,y,0};
    tire.diameter=100;
    tire.wheel=tire.grounded=true;
    car.sprites.push_back(tire);
    return car;
}
void clearance() {
    PresentationRoad road;
    road.level_ground=true;
    road.triangles={plane(-500),plane(0),plane(-12,.3f)};
    auto car=wheel_at(-18);
    road.seat_vehicles(std::span(&car,1),road.triangles);
    const auto& tire=car.sprites.front();
    float closest=-1000;
    // With zero steer and spin the displayed mesh is in world axes.
    for(const auto& face:n64::rally_wheel())for(const auto& point:face.corners) {
        const float x=point[0]*n64::tire_radius(tire);
        const float y=tire.position[1]+point[1]*n64::tire_radius(tire);
        closest=std::max(closest,y-(-12+.3f*x));
    }
    require(closest<=.01f && closest>=-1,"Tread did not meet the banked road beneath the overpass");
    require(std::abs(tire.position[1]-car.position[1]-50)<.01f,"Wheel detached from its chassis");
    road.triangles={plane(-500),plane(0),plane(-32)};
    car=wheel_at(42);
    road.seat_vehicles(std::span(&car,1),road.triangles);
    require(std::abs(car.sprites.front().position[1]+43.516f+32)<.01f,"Compressed tire missed the raised lane stripe");
    car=wheel_at(-200);
    car.sprites.front().grounded=false;
    road.seat_vehicles(std::span(&car,1),road.triangles);
    require(car.sprites.front().position[1]==-200,"Airborne tire snapped to a deck");
    road.triangles={plane(-500)};
    car=wheel_at(-18);
    road.seat_vehicles(std::span(&car,1),road.triangles);
    require(std::abs(car.sprites.front().position[1]+43.516f)<.01f,"Car beneath the ramp missed the floor");
    road.triangles={{{{-500,0,-500},{500,-256,-500},{0,-128,500}}}};
    car=wheel_at(-18);
    road.seat_vehicles(std::span(&car,1),road.triangles);
    require(car.sprites.front().position[1]<-170,"First axle clipped into the side of a ground-level ramp");
}

void starting_straights(const srf::Rom& rom) {
    using namespace srf;
    for(const auto& course:courses) {
        const auto world=extract_world(rom,extract_course_scene(rom,course.id));
        for(auto type:{PlayerCar::f_type,PlayerCar::coupe,PlayerCar::four_wd}) {
            NativeRace race(rom,type,course.id);
            auto road=presentation_surfaces(world,course.id,race.bridge_poses());
            unsigned grounded_frames=0;
            for(unsigned phase=0;phase<110;++phase) {
                const auto previous=race.racers()[race.player_index()];
                race.step(0x10,4);
                const auto& player=race.racers()[race.player_index()];
                auto pose=vehicle_pose(rom,previous,player,true,1,0);
                auto surface=road.sample(race.bridge_poses());
                road.seat_vehicles(std::span(&pose,1),surface);
                bool sampled=false;
                for(const auto& wheel:pose.sprites)if(wheel.wheel && wheel.grounded) {
                    const auto [x,y,z]=wheel.position;
                    const float bottom=y+n64::tire_radius(wheel);
                    const auto deck=road_at(surface,x,z,bottom);
                    if(!deck)continue;
                    require(bottom-deck->y<1.f,"Tire below the road on "+std::string(course.name)+" at phase "+std::to_string(phase));
                    sampled=true;
                }
                grounded_frames+=sampled;
            }
            require(grounded_frames>=40,"Starting straight missing from "+std::string(course.name));
        }
    }
}
void battle_grid_wheels(const srf::Rom& rom) {
    using namespace srf;
    bool rotated_grid=false;
    for(const auto& course:battle_courses) {
        LocalRace race(rom,course,PlayerCar::rally_truck,PlayerCar::four_wd,false);
        const auto check=[&] {
            for(unsigned i=0;i<race.count();++i) {
                const auto& car=race.car(i);
                const auto heading=car.body.word(0x24);
                rotated_grid|=heading!=0;
                const auto pose=vehicle_pose(rom,car,car,true,0,std::uint8_t(heading>>8));
                unsigned wheels=0;
                for(const auto& sprite:pose.sprites)if(sprite.wheel) {
                    ++wheels;
                    require(std::abs(sprite.steer)<.001f,"Starting wheel is turned relative to the chassis");
                }
                require(wheels==4,"Battle Trax grid must display four wheels per car");
            }
        };
        check();
        race.step({0x11,0x12});
        race.reset();
        check();
    }
    require(rotated_grid,"Battle grid wheel test must include a nonzero starting heading");
}
void lunar_rover_wheels(const srf::Rom& rom) {
    using namespace srf;
    NativeRace race(rom,PlayerCar::lunar_rover,CourseId::lunar_outpost);
    PresentationRoad flat;
    flat.level_ground=true;
    float rest_height=0;
    bool steered=false,compressed=false;
    for(unsigned phase=0;phase<84;++phase) {
        const auto previous=race.racers().back();
        race.step(phase<65?0:0x11);
        if(phase<63)continue;
        const auto& rover=race.racers().back();
        // LAN passes player=false when building the other driver's pose.
        for(bool player:{true,false}) {
            auto pose=vehicle_pose(rom,previous,rover,player,.5f,0);
            require(pose.sprites.size()==4,"Lunar Rover must show all four wheels");
            flat.seat_vehicles(std::span(&pose,1),{});
            const auto& front=pose.sprites[0];
            const auto& rear=pose.sprites[3];
            const float wheelbase=std::hypot(front.position[0]-rear.position[0],front.position[2]-rear.position[2]);
            const float radius=n64::tire_radius(front);
            require(2*radius/wheelbase>.35f && 2*radius/wheelbase<.37f,
                    "Lunar Rover tire diameter is out of proportion to its wheelbase");
            const float height=front.position[1]-pose.position[1];
            if(phase==63)rest_height=height;
            compressed|=std::abs(height-rest_height)>2;
            for(const auto& wheel:pose.sprites) {
                steered|=std::abs(wheel.steer)>.05f;
                if(!wheel.grounded)continue;
                require(std::abs(wheel.position[1]+n64::tire_contact_extent(pose,wheel,0,0))<4,
                        "Lunar Rover tire floated or sank on the starting straight");
            }
        }
    }
    require(steered && compressed,"Lunar Rover test missed steering or suspension movement");

    float half_width=0,outer_radius=0;
    for(const auto& face:n64::rover_wheel())for(const auto& point:face.corners) {
        half_width=std::max(half_width,std::abs(point[0]));
        outer_radius=std::max(outer_radius,std::hypot(point[1],point[2]));
    }
    require(half_width>.25f*outer_radius && half_width<.31f*outer_radius,
            "Lunar Rover wire tire is out of proportion across its tread");

    // Compare the real rotating mesh against a bank, including its rounded shoulders.
    auto car=wheel_at(-18);
    car.descriptor=lunar_rover_shell;
    auto& wheel=car.sprites.front();
    wheel.diameter=n64::visual_tire_diameter(race.racers().back(),0);
    for(float steer:{-.45f,.45f})for(float spin:{0.f,.19f}) {
        wheel.position[1]=-18;
        wheel.steer=steer;
        wheel.spin=spin;
        const std::array<RoadTriangle,1> bank{plane(-12,.3f)};
        flat.seat_vehicles(std::span(&car,1),bank);
        std::vector<GpuVertex> vertices;
        n64::draw_car(vertices,car,false,[](const auto& point){return point;});
        require(!vertices.empty(),"Lunar Rover tire mesh missing");
        float penetration=-1000;
        for(const auto& vertex:vertices)penetration=std::max(penetration,vertex.y-(-12+.3f*vertex.x));
        require(penetration<.05f && penetration> -2,"Steered Lunar Rover tire lost contact on a bank");
    }
}
void forest_paint_support(const srf::Rom& rom) {
    constexpr auto course=srf::CourseId::kings_forest;
    const auto world=srf::extract_world(rom,srf::extract_course_scene(rom,course));
    const auto model=std::ranges::find(world.models,0xd824u,&srf::WorldModel::descriptor_address);
    const auto instance=std::ranges::find(world.instances,0xd824u,&srf::WorldInstance::visual_descriptor);
    require(model!=world.models.end() && instance!=world.instances.end(),"King's Forest crest geometry is missing");
    const auto road=presentation_surfaces(world,course);
    const auto dash=std::ranges::find_if(model->primitives,[](const auto& face){return face.attributes[1]==0x0d && face.attributes[2]==0x1e;});
    require(dash!=model->primitives.end(),"King's Forest crest dash is missing");
    std::array<double,3> center{};
    for(auto index:dash->indices) {
        const auto point=srf::world_position(model->frames.front().at(index),*instance);
        for(unsigned i=0;i<3;++i)center[i]+=point[i]/dash->indices.size();
    }
    const auto support=road_at(road.triangles,float(center[0]),float(center[2]),float(center[1]));
    require(support && support->y>center[1]+20,"The crest dash must not become a tire-support surface");
}
void lunar_tunnel_clearance() {
    using namespace srf;
    World world;
    add_custom_models(world,CourseId::lunar_outpost);
    const auto road=presentation_surfaces(world,CourseId::lunar_outpost);
    const auto walls=road.camera_surface(CourseId::lunar_outpost);
    for(unsigned i=lunar_tunnel_entry;i<lunar_tunnel_exit;++i) {
        const auto a=world.route_points.at(i).position,b=world.route_points.at(i+1).position;
        const std::array<float,3> car{(a.x+b.x)*.5f,(a.y+b.y)*.5f-160.f,(a.z+b.z)*.5f};
        const auto floor=road_at(road.triangles,car[0],car[2],0);
        require(floor && floor->y>1700,"Tunnel road must sit below the plain, without ceiling support");
        const auto roof=road_at(walls,car[0],car[2],-1000);
        require(roof && roof->y<0,"Tunnel roof is missing its rock cover above the plain");
        const float yaw=std::atan2(float(a.x-b.x),float(b.z-a.z));
        require(unobstructed_chase_distance(car,yaw,-.25f,1450.f,walls)==1450.f,
                "Standard far chase cannot fit under the tunnel roof");
        const auto ceiling=unobstructed_chase_distance(car,0,-1.5707963f,4000.f,walls);
        require(ceiling>1150 && ceiling<1550,"Orbit camera could pass through the underground ceiling");
        const auto side=unobstructed_chase_distance(car,yaw+1.5707963f,0,4000.f,walls);
        require(side>1550 && side<2050,"Orbit camera could pass through a tunnel side wall");
    }
}
}
int wmain() {
    try {
        clearance();
        lunar_tunnel_clearance();
        const auto path=_wgetenv(L"SRF_ROM");
        if(!path)return 77;
        const auto rom=srf::Rom::load(path);
        forest_paint_support(rom);
        lunar_rover_wheels(rom);
        battle_grid_wheels(rom);
        starting_straights(rom);
        std::cout<<"Wheel clearance, overlapping decks and all stock starting straights passed\n";
        return 0;
    } catch(const std::exception& error) {std::cerr<<error.what()<<'\n';return 1;}
}
