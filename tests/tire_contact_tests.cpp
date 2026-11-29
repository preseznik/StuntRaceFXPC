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
}
int wmain() {
    try {
        clearance();
        const auto path=_wgetenv(L"SRF_ROM");
        if(!path)return 77;
        const auto rom=srf::Rom::load(path);
        forest_paint_support(rom);
        starting_straights(rom);
        std::cout<<"Wheel clearance, overlapping decks and all stock starting straights passed\n";
        return 0;
    } catch(const std::exception& error) {std::cerr<<error.what()<<'\n';return 1;}
}
