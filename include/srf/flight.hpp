#pragma once

#include "srf/event_speed.hpp"
#include "srf/fixed_step_clock.hpp"
#include "srf/lap_timer.hpp"
#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <vector>

namespace srf::flight {

struct Vec {
    float x{}, y{}, z{};
    bool operator==(const Vec&) const = default;
};

constexpr Vec operator+(Vec a, Vec b) { return {a.x+b.x,a.y+b.y,a.z+b.z}; }
constexpr Vec operator-(Vec a, Vec b) { return {a.x-b.x,a.y-b.y,a.z-b.z}; }
constexpr Vec operator*(Vec v, float scale) { return {v.x*scale,v.y*scale,v.z*scale}; }
constexpr float dot(Vec a, Vec b) { return a.x*b.x+a.y*b.y+a.z*b.z; }
constexpr Vec cross(Vec a, Vec b) { return {a.y*b.z-a.z*b.y,a.z*b.x-a.x*b.z,a.x*b.y-a.y*b.x}; }
float length(Vec v);
Vec unit(Vec v);
Vec forward(float yaw, float pitch);
bool passed_checkpoint_plane(Vec from,Vec to,Vec center,Vec direction);

struct Gate { Vec center, direction; float radius; };
struct BoostPickup { unsigned after_gate; Vec position; };
struct Course {
    static constexpr unsigned gate_count=25, finish_gate=gate_count-1;
    static constexpr unsigned village_gate=1, carrier_gate=4, tunnel_in=9,
        tunnel_turn=10, tunnel_out=11, lake_gate=16, summit_gate=19;
    static constexpr float hull_radius=12.f;
    static constexpr float tunnel_radius=88.f;
    static constexpr Vec entrance{520,185,-174}, outlet{548,214,580};
    static constexpr Vec crater{-150,0,295};
    static constexpr Vec village{-977,0,-905}, carrier{-46,0,-2065};
    static constexpr Vec mountain{651,0,848}, lake{953,65,635};
    static constexpr float lake_radius_x=151.f,lake_radius_z=115.f;
    static constexpr float carrier_half_length=285.f, carrier_deck=36.f;
    static constexpr float pickup_radius=32.f, pickup_pull_radius=88.f;
    static constexpr Vec arena{0,540,0};
    static constexpr float arena_radius=2510.f;
    static constexpr std::array<Vec,4> dogfight_spawns{{{-1650,275,-1190},{1540,270,-1080},
        {1490,300,1200},{-1550,285,1120}}};
    static constexpr std::array<Vec,8> shields{{{-1350,175,350},{-720,155,-1350},
        {1230,200,-970},{1400,220,650},{565,220,1390},{-920,235,1140},
        {-410,680,550},{170,155,-2150}}};
    static constexpr std::array<Gate,8> dogfight_rings{{
        {{-1600,165,-170},{0,0,1},66},{{-560,170,-1640},{1,0,0},66},
        {{960,165,-1510},{1,0,0},66},{{1585,230,340},{0,0,1},66},
        {{250,195,1600},{1,0,0},66},{{-1140,220,955},{0,0,1},66},
        {{-150,750,300},{1,0,0},78},{{-120,175,-2135},{1,0,0},66}
    }};
    Vec start{-1510,84,-710};
    std::array<Gate,gate_count> gates;
    std::array<BoostPickup,7> boost_pickups;

    Course();
    const Gate& start_finish() const { return gates.back(); }
    float altitude(float x,float z) const;
    std::optional<float> water_level(Vec point) const;
    float terrain_height(float x,float z,bool ridge) const;
    float lake_distance(float x,float z) const;
    static float carrier_half_width(float x);
    float tunnel_progress(Vec point) const;
    Vec tunnel_center(float t) const;
    Vec tunnel_wall(float t,float angle) const;
    bool inside_tunnel(Vec point,float clearance=0) const;
    bool solid(Vec point,float clearance) const;
    bool blocked(Vec point,float clearance=hull_radius) const;
};

bool crosses_gate(const Gate& gate,Vec from,Vec to,float clearance=Course::hull_radius);

struct Input { float turn{},climb{}; bool accelerate{},brake{},boost{},recover{},fire{},maneuver{}; unsigned pace_reduction{}; int side_action{}; };
struct Craft {
    Vec position;
    float yaw{},pitch{},bank{},speed{},boost_charge=1.f;
    bool boosting{};
    bool operator==(const Craft&) const = default;
};

struct Pulse {
    Vec head, direction, right;
    unsigned ticks_left{};
    Vec travel(unsigned ticks=1) const {return direction*(6.4f*ticks);}
    float contact(Vec from,Vec to,Vec movement,float radius) const;
};
std::array<Pulse,2> wing_pulses(const Craft&);
struct Impact { Vec point, normal; unsigned ticks_left{}; bool on_pilot{}; };
struct WaterWake { Vec position, side; float strength{}; unsigned tick{}; };
struct WaterImpact { Vec position; unsigned tick{}; };
struct GroundImpact { Vec position; unsigned tick{}; };
enum class RunMode { race, dogfight, time_trial };
enum class Maneuver { none, barrel_roll, loop, half_loop_exit };
enum class DogfightDifficulty { easy, normal, hard };

class Run {
public:
    static constexpr unsigned rate=FixedStepClock::frequency;
    static constexpr unsigned countdown_ticks=3*rate;
    static constexpr unsigned recovery_penalty=3*rate;
    static constexpr unsigned pulse_lifetime=60,impact_lifetime=32,slowdown_ticks=rate;
    static constexpr unsigned fire_interval=14;
    static constexpr unsigned max_health=160,pulse_damage=9,max_shield=60,respawn_delay=rate,reset_protection=rate;
    static constexpr unsigned surge_duration=rate*2;
    explicit Run(const Course& course,unsigned seat=0,unsigned drivers=1,EventSpeed speed=EventSpeed::entry,
                 RunMode mode=RunMode::race,unsigned race_laps=1);

    void restart();
    void step(Input input);
    void set_paused(bool paused) { paused_=paused; }
    bool paused() const { return paused_; }
    bool finished() const { return next_gate_==course_.gates.size(); }
    unsigned next_gate() const { return next_gate_; }
    bool missed_checkpoint() const;
    unsigned countdown() const { return countdown_; }
    float approach_progress() const { return 1.f-float(countdown_)/countdown_ticks; }
    unsigned recoveries() const { return recoveries_; }
    std::uint64_t time_ticks() const { return time_+std::uint64_t(recoveries_)*recovery_penalty; }
    bool time_trial() const { return mode_==RunMode::time_trial; }
    unsigned lap() const { return finished()?race_laps_:laps_.completed()+1; }
    unsigned race_laps() const { return race_laps_; }
    const LapTimer& laps() const { return laps_; }
    const Craft& craft() const { return craft_; }
    float power() const { return power_; }
    bool pickup_active(std::size_t index) const { return !pickups_[index].collected; }
    Vec pickup_position(std::size_t index) const { return pickups_[index].position; }
    bool pickup_pulling(std::size_t index) const { return pickups_[index].pulling; }
    bool refill_notice() const { return refill_ticks_!=0; }
    bool slowed() const { return slow_ticks_!=0; }
    const auto& pulses() const { return pulses_; }
    const auto& impacts() const { return impacts_; }
    const auto& wake() const { return wake_; }
    const auto& water_impact() const { return water_impact_; }
    const auto& ground_impact() const { return ground_impact_; }
    unsigned scene_ticks() const { return ticks_; }
    unsigned down_ticks() const { return down_ticks_; }
    bool protected_from_hits() const { return protected_ticks_!=0; }
    bool visible() const { return down_ticks_?water_impact_ ||
        (ground_impact_ && down_ticks_>respawn_delay-respawn_delay/3):!protected_ticks_ || (protected_ticks_/9)%2==0; }
    float health() const { return health_; }
    unsigned shield() const { return shield_; }
    unsigned surge_ticks() const { return surge_ticks_; }
    Maneuver maneuver() const { return stunt_.kind; }
    float camera_yaw() const;
    std::uint32_t digest(std::uint32_t seed) const;
    void resume_for_finish_camera();

private:
    friend class Grid;
    struct Target { Vec from,to; bool active; };
    const Course& course_;
    const float power_;
    const RunMode mode_;
    const unsigned race_laps_;
    LapTimer laps_;
    Vec start_;
    Craft craft_;
    unsigned next_gate_{},countdown_{},recoveries_{};
    std::uint64_t time_{};
    bool paused_{};
    bool missed_gate_{};
    struct Flick { int previous{},first{};unsigned tick{}; };
    std::array<Flick,2> gestures_{};
    int previous_side_action_{};
    struct Stunt { Maneuver kind{}; unsigned age{}; float pitch{},bank{},side{}; } stunt_;
    struct Pickup { Vec position; bool collected{},pulling{}; };
    std::array<Pickup,std::tuple_size_v<decltype(Course::boost_pickups)>> pickups_{};
    std::array<Pulse,2*((pulse_lifetime+fire_interval-1)/fire_interval)> pulses_{};
    std::array<Impact,8> impacts_{};
    unsigned refill_ticks_{},fire_cooldown_{},slow_ticks_{};
    unsigned ticks_{},down_ticks_{},protected_ticks_{},health_delay_{},shield_{},wake_head_{},surge_ticks_{};
    float health_=max_health;
    std::array<WaterWake,32> wake_{};
    std::optional<WaterImpact> water_impact_;
    std::optional<GroundImpact> ground_impact_;
    void respawn();
    void reset_pickups();
    void approach_grid();
    bool move(Input input);
    Vec fly_maneuver(Input input);
    void fire_volley();
    void trace_pulses(std::span<const Target> targets={},unsigned seat=0,std::span<unsigned> hits={});
    void slow_down();
    void attract_pickups();
    void skim_water();
    void go_down(std::optional<float> water={});
    bool damage(unsigned points);
};

class Grid {
public:
    static constexpr unsigned capacity=4;
    static constexpr unsigned max_kill_goal=15, default_kill_goal=5;
    static constexpr unsigned coop_waves=5,max_coop_waves=20,max_coop_enemies=8;
    static constexpr float coop_spawn_clearance=950.f;
    explicit Grid(const Course& course,unsigned drivers,EventSpeed speed=EventSpeed::entry,unsigned kill_goal=0,
                  unsigned race_laps=1,DogfightDifficulty difficulty=DogfightDifficulty::hard,bool coop=false,unsigned wave_limit=coop_waves);
    void restart();
    void step(std::span<const Input> inputs);
    const std::vector<Run>& pilots() const { return pilots_; }
    bool finished() const;
    unsigned winner() const { return winner_.value_or(unsigned(pilots_.size())); }
    unsigned position(unsigned seat) const;
    unsigned kill_goal() const { return kill_goal_; }
    unsigned kills(unsigned seat) const { return kills_[seat]; }
    bool shield_active(unsigned index) const { return shield_cooldown_[index]==0; }
    bool coop() const { return coop_; }
    bool combat() const { return coop_ || kill_goal_; }
    const std::vector<Run>& enemies() const { return enemies_; }
    unsigned waves_cleared() const { return waves_cleared_; }
    unsigned wave_limit() const { return wave_limit_; }
    unsigned wave() const { return wave_limit_?std::min(waves_cleared_+1,wave_limit_):waves_cleared_+1; }
    unsigned reinforcement_ticks() const { return reinforcement_ticks_; }
    unsigned enemies_left() const;
    unsigned squad_alive() const;
    unsigned result(unsigned seat) const { return coop_?waves_cleared_:kill_goal_?kills_[seat]:unsigned(pilots_[seat].finished()); }
    Input controls_for(unsigned seat) const;
    std::uint32_t digest() const;
private:
    const Course& course_;
    const unsigned kill_goal_;
    const unsigned race_laps_;
    const DogfightDifficulty difficulty_;
    const EventSpeed speed_;
    const bool coop_;
    const unsigned wave_limit_;
    std::vector<Run> pilots_;
    std::vector<Run> enemies_;
    std::optional<unsigned> winner_;
    std::array<unsigned,capacity> finishing_positions_{};
    std::array<unsigned,capacity> kills_{};
    std::array<unsigned,Course::shields.size()> shield_cooldown_{};
    unsigned finishers_{};
    unsigned ticks_{},finish_tick_{};
    unsigned waves_cleared_{},reinforcement_ticks_{},reinforcements_pending_{};
    void start_wave();
    void spawn_reinforcements();
    void step_coop(std::span<const Input> inputs);
    void collect_shields(std::span<const bool> moved);
    Input combat_input(const Run& pilot,std::span<const Run> opponents,unsigned seat,DogfightDifficulty difficulty,bool can_resupply) const;
};

// Deterministic reference inputs for the build's course check and gameplay tests.
Input reference_input(const Course& course,const Run& run,bool digital=false,bool use_boost=false);
Input bot_input(const Course& course,const Run& run,unsigned seat);

}
