#pragma once

#include "srf/event_speed.hpp"
#include "srf/fixed_step_clock.hpp"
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

struct Gate { Vec center, direction; float radius; };
struct Course {
    static constexpr unsigned gate_count=20;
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
    static constexpr float pickup_radius=22.f;
    static constexpr std::array<Vec,7> boost_pickups{{{-936,35,-1255},{-30,58,-2110},{1050,89,571},
        {-528,48,-1910},{770,107,-855},{422,155,1090},{530,392,124}}};
    Vec start{-1510,84,-710};
    std::array<Gate,gate_count> gates;

    Course();
    float altitude(float x,float z) const;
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

struct Input { float turn{},climb{}; bool accelerate{},brake{},boost{},recover{},fire{}; };
struct Craft {
    Vec position;
    float yaw{},pitch{},bank{},speed{},boost_charge=1.f;
    bool boosting{};
    bool operator==(const Craft&) const = default;
};

struct Pulse { Vec head, direction, right; unsigned ticks_left{}; };
struct Impact { Vec point, normal; unsigned ticks_left{}; bool on_pilot{}; };

class Run {
public:
    static constexpr unsigned rate=FixedStepClock::frequency;
    static constexpr unsigned countdown_ticks=3*rate;
    static constexpr unsigned recovery_penalty=3*rate;
    static constexpr unsigned pulse_lifetime=60,impact_lifetime=32,slowdown_ticks=rate;
    explicit Run(const Course& course,unsigned seat=0,unsigned drivers=1,EventSpeed speed=EventSpeed::entry);

    void restart();
    void step(Input input);
    void set_paused(bool paused) { paused_=paused; }
    bool paused() const { return paused_; }
    bool finished() const { return next_gate_==course_.gates.size(); }
    unsigned next_gate() const { return next_gate_; }
    unsigned countdown() const { return countdown_; }
    unsigned recoveries() const { return recoveries_; }
    std::uint64_t time_ticks() const { return time_+recoveries_*recovery_penalty; }
    const Craft& craft() const { return craft_; }
    float power() const { return power_; }
    bool pickup_active(std::size_t index) const { return !collected_[index]; }
    bool refill_notice() const { return refill_ticks_!=0; }
    bool slowed() const { return slow_ticks_!=0; }
    const auto& pulses() const { return pulses_; }
    const auto& impacts() const { return impacts_; }
    std::uint32_t digest(std::uint32_t seed) const;

private:
    friend class Grid;
    struct Target { Vec from,to; bool active; };
    const Course& course_;
    const float power_;
    Vec start_;
    Craft craft_;
    unsigned next_gate_{},countdown_{},recoveries_{};
    std::uint64_t time_{};
    bool paused_{};
    std::array<bool,Course::boost_pickups.size()> collected_{};
    static constexpr unsigned fire_interval=14;
    std::array<Pulse,2*((pulse_lifetime+fire_interval-1)/fire_interval)> pulses_{};
    std::array<Impact,8> impacts_{};
    unsigned refill_ticks_{},fire_cooldown_{},slow_ticks_{};
    void respawn();
    bool move(Input input);
    void fire_volley();
    void trace_pulses(std::span<const Target> targets={},unsigned seat=0,std::span<bool> hits={});
    void slow_down();
};

class Grid {
public:
    static constexpr unsigned capacity=4;
    explicit Grid(const Course& course,unsigned drivers,EventSpeed speed=EventSpeed::entry);
    void restart();
    void step(std::span<const Input> inputs);
    const std::vector<Run>& pilots() const { return pilots_; }
    bool finished() const;
    unsigned winner() const { return winner_.value_or(unsigned(pilots_.size())); }
    unsigned position(unsigned seat) const;
    std::uint32_t digest() const;
private:
    const Course& course_;
    std::vector<Run> pilots_;
    std::optional<unsigned> winner_;
    std::array<unsigned,capacity> finishing_positions_{};
    unsigned finishers_{};
    unsigned ticks_{},finish_tick_{};
};

// Deterministic reference inputs for the build's course check and gameplay tests.
Input reference_input(const Course& course,const Run& run,bool digital=false,bool use_boost=false);
Input bot_input(const Course& course,const Run& run,unsigned seat);

}
