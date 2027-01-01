#pragma once
#include "srf/world.hpp"
#include "srf/race.hpp"

namespace srf {
inline constexpr std::uint16_t kestrel_shell=0x7000, mesa_land=0x7001, mesa_road=0x7002, mesa_wheel=0x7003, cargo_shell=0x7004, city_land=0x7005, city_road=0x7006;
inline constexpr std::uint16_t lunar_land=0x7007, lunar_road=0x7008, lunar_module=0x7009, lunar_rocket=0x700a;
inline constexpr std::uint16_t lunar_rover_shell=0x700b, lunar_start_lights=0x700c;
inline constexpr std::uint16_t rally_truck_shell=0x700d; // Procedural mesh built by the renderer.
inline constexpr std::uint8_t lunar_sign_white=29, lunar_sign_amber=30, lunar_sign_teal=31;
inline constexpr std::uint8_t lunar_light_red=32, lunar_light_green=33;
inline constexpr Vertex lunar_rocket_berth{-21250,-405,5100};
inline constexpr Vertex lunar_start_lights_origin{-16500,-829,-6900};
inline constexpr std::uint16_t classic_gt_shell=0x7010, buggy_shell=0x7011, drift_shell=0x7012;
inline constexpr std::uint16_t comet_shell=0x7013, scout_shell=0x7014, dusk_shell=0x7015;
std::array<WorldModel,6> island_cars();
constexpr bool island_car_shell(unsigned id){return id>=classic_gt_shell && id<=dusk_shell;}
constexpr bool authored_model(unsigned id) {
    return (id>=kestrel_shell && id<=lunar_start_lights) || island_car_shell(id);
}
constexpr unsigned authored_road_sections(unsigned id) {
    if(id==mesa_road)return ember_mesa.route_points;
    if(id==city_road)return kasumi_loop.route_points;
    if(id==lunar_road)return lunar_outpost.route_points;
    return 0;
}
struct VehicleState;
void resolve_kasumi_wall(VehicleState&,RacePosition previous,const std::array<std::uint16_t,9>& orientation);
struct VehicleTuning;
enum class PlayerCar : std::uint8_t;
void configure_custom_car(PlayerCar,Vehicle&,VehicleTuning&);
Scene kasumi_scene();
std::span<const Vertex> kasumi_lamps();
Scene mesa_scene();
Scene lunar_scene();
inline constexpr unsigned lunar_tunnel_entry=142,lunar_tunnel_exit=153;
std::span<const Vertex> lunar_tunnel_lamps();
std::vector<CollisionShape> custom_collision(const Scene&);
void add_custom_course_walls(std::vector<CourseWall>&,const Scene&);
using MesaSurface = WheelSurface;
std::optional<MesaSurface> custom_surface(unsigned descriptor,unsigned section,RacePosition wheel);
void add_custom_models(World&, CourseId);
}
