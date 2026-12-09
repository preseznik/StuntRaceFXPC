#pragma once

#include "srf/flight.hpp"
#include <array>
#include <cstdint>
#include <span>
#include <vector>

namespace srf::watercraft {
using flight::Vec;
enum class Model : std::uint8_t { skimmer, switchback };

struct Wave { float height{},dx{},dz{},vertical_speed{},swell{}; };
Wave surface(float x,float z,float seconds);

class WaveField {
public:
    void activate(Vec position,unsigned tick);
    Wave sample(float x,float z,float seconds) const;
    const auto& starts() const { return starts_; }
private:
    std::array<unsigned,3> starts_{};
};

float land_height(float x,float z);

struct Gate { Vec center, direction; float half_width; };
struct Ramp {
    Vec approach, direction;
    float width, length, rise;
    unsigned gate;
    Vec local(Vec point) const;
    float height(float distance) const;
    float slope(float distance) const;
    Vec lip() const { return approach+direction*length; }
};

struct Course {
    static constexpr unsigned gate_count=16;
    static constexpr Vec start{251,0,-203};
    std::array<Gate,gate_count> gates;
    static const std::array<Ramp,2> ramps;
    static Vec boat_center();
    Course();
};

bool crosses_gate(const Gate& gate,Vec from,Vec to);
struct Input { float steer{},throttle{}; bool brake{},recover{}; float trim{}; bool tricks=true; };
enum class Trick : std::uint8_t { none, backflip, roll_left, roll_right, dive };
struct TrickPose { Trick kind{}; float pitch{},roll{},crouch{}; };
struct Ski {
    Vec position,velocity;
    float yaw{},pitch{},roll{},trim{},crest_rise{};
    bool on_water=true,on_ramp=false,submerged=false;
};
struct Wake { Vec position,side; unsigned tick{}; };
struct DolphinEncounter { unsigned gate{}, tick{}; float speed{}; };

class Run {
public:
    static constexpr unsigned rate=FixedStepClock::frequency;
    static constexpr unsigned countdown_ticks=3*rate;
    explicit Run(const Course& course,Model model=Model::skimmer,unsigned lane=0,EventSpeed speed=EventSpeed::entry):
        course_(course),model_(model),lane_(lane),power_(event_power(speed)){restart();}

    void restart();
    void step(Input input,const WaveField* shared=nullptr);
    const Ski& ski() const { return ski_; }
    float power() const { return power_; }
    Model model() const { return model_; }
    float seconds() const { return float(scene_ticks_)/rate; }
    unsigned countdown() const { return countdown_; }
    unsigned next_gate() const { return next_gate_; }
    unsigned recoveries() const { return recoveries_; }
    unsigned time_ticks() const { return time_+recoveries_*3*rate; }
    bool finished() const { return next_gate_==Course::gate_count; }
    unsigned scene_ticks() const { return scene_ticks_; }
    const auto& wake() const { return wake_; }
    const DolphinEncounter& dolphin() const { return dolphin_; }
    const WaveField& water() const { return water_; }
    TrickPose trick_pose() const;

private:
    const Course& course_;
    Model model_;
    unsigned lane_;
    const float power_;
    Ski ski_;
    WaveField water_;
    std::array<Wake,27> wake_{};
    DolphinEncounter dolphin_{};
    struct Flick { int previous{},first{}; unsigned tick{}; };
    std::array<Flick,2> flicks_{};
    struct Stunt { Trick kind{}; unsigned started{},duration{},splash{}; };
    Stunt stunt_{};
    bool trick_used_{};
    unsigned countdown_{},next_gate_{},recoveries_{},time_{},scene_ticks_{},wake_head_{};
    void reset_ski(const WaveField& waves);
    void read_trick(Input input,Wave water,bool airborne);
    friend class Grid;
};

Input reference_input(const Course& course,const Run& run,bool shortcuts=false);
Input bot_input(const Course& course,const Run& run,unsigned seat,const WaveField* shared=nullptr,bool shortcuts=false);

struct ChasePose { float yaw, height, pitch; };

class ChaseCamera {
public:
    static constexpr float driving_pitch=-.43f;
    ChasePose update(const Ski& ski,float water_height,float elapsed);
    void reset() { initialized_=false; }
private:
    ChasePose pose_{};
    bool initialized_{};
};

struct DolphinPose { Vec position; float yaw, pitch, spray; };
std::optional<DolphinPose> dolphin_pose(const Course& course,const Run& run,const WaveField& waves,float seconds);

class Grid {
public:
    static constexpr unsigned capacity=4;
    Grid(const Course& course,std::span<const Model> models,EventSpeed speed=EventSpeed::entry);
    std::span<const Run> pilots() const { return pilots_; }
    void restart();
    void step(std::span<const Input> inputs);
    bool finished() const;
    float seconds() const { return float(ticks_)/Run::rate; }
    const WaveField& water() const { return water_; }
    unsigned winner() const { return finishers_?finish_order_[0]:unsigned(pilots_.size()); }
    unsigned position(unsigned seat) const;
    std::uint32_t digest() const;
private:
    const Course& course_;
    WaveField water_;
    std::vector<Run> pilots_;
    std::array<unsigned,capacity> finish_order_{};
    unsigned finishers_{},ticks_{};
};
}
