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

struct Gate { Vec center, direction; float half_width, half_height{}; };
struct Ramp {
    Vec approach, direction;
    float width, length, rise;
    unsigned gate;
    Vec local(Vec point) const;
    float height(float distance) const;
    float slope(float distance) const;
    std::optional<float> landing(Vec from,Vec to,float previous_deck,float deck) const;
    Vec lip() const { return approach+direction*length; }
};

struct Course {
    static constexpr unsigned gate_count=20, finish_gate=gate_count-1, race_laps=3, arch_gate=14, whirlpool_gate=16;
    static constexpr Vec start{251,0,-203};
    static constexpr Vec whirlpool{484,0,-64};
    static constexpr float whirlpool_radius=38.f;
    static constexpr float arch_half_width=7.8f, arch_half_height=6.5f;
    std::array<Gate,gate_count> gates;
    static const std::array<Ramp,3> ramps;
    static Vec boat_center();
    static Vec arch_center();
    static Vec arch_local(Vec point);
    static bool in_arch(Vec point);
    Course();
    const Gate& start_finish() const { return gates.back(); }
};

bool crosses_gate(const Gate& gate,Vec from,Vec to);
struct Input { float steer{},throttle{}; bool brake{},recover{}; float trim{}; bool tricks=true; int handstand_direction{},side_action{}; };
enum class Trick : std::uint8_t { none, backflip, roll_left, roll_right, dive };
struct TrickPose { Trick kind{}; float pitch{},roll{},crouch{}; };
struct Ski {
    Vec position,velocity;
    float yaw{},pitch{},roll{},trim{},crest_rise{};
    bool on_water=true,on_ramp=false,submerged=false,on_land=false;
};
struct Wake { Vec position,side; unsigned tick{}; };
struct DolphinEncounter { unsigned gate{}, tick{}; float speed{}; };

class Run {
public:
    static constexpr unsigned rate=FixedStepClock::frequency;
    static constexpr unsigned countdown_ticks=3*rate;
    static constexpr unsigned unlimited_laps=0;
    explicit Run(const Course& course,Model model=Model::skimmer,unsigned lane=0,EventSpeed speed=EventSpeed::entry,unsigned laps=1):
        course_(course),model_(model),lane_(lane),power_(event_power(speed)),laps_(laps){restart();}

    void restart();
    void step(Input input,const WaveField* shared=nullptr);
    const Ski& ski() const { return ski_; }
    float power() const { return power_; }
    Model model() const { return model_; }
    float seconds() const { return float(scene_ticks_)/rate; }
    unsigned countdown() const { return countdown_; }
    unsigned next_gate() const { return next_gate_; }
    bool missed_checkpoint() const;
    bool started() const { return started_; }
    unsigned lap() const { return finished()?laps_:lap_timer_.completed()+1; }
    unsigned laps() const { return laps_; }
    bool time_trial() const { return laps_==unlimited_laps; }
    const LapTimer& lap_timer() const { return lap_timer_; }
    unsigned recoveries() const { return recoveries_; }
    std::uint64_t time_ticks() const { return time_+std::uint64_t(recoveries_)*3*rate; }
    bool finished() const { return !time_trial() && lap_timer_.completed()==laps_; }
    unsigned scene_ticks() const { return scene_ticks_; }
    const auto& wake() const { return wake_; }
    const DolphinEncounter& dolphin() const { return dolphin_; }
    const WaveField& water() const { return water_; }
    TrickPose trick_pose() const;
    unsigned score() const { return score_; }
    unsigned last_score() const { return scene_ticks_<=score_until_?last_score_:0; }
    unsigned last_chain() const { return last_chain_; }
    unsigned wipeouts() const { return wipeouts_; }
    unsigned swim_ticks() const { return swim_ticks_; }
    unsigned stranded_ticks() const { return stranded_ticks_; }
    bool visible() const { return !blink_ticks_ || (blink_ticks_/9)%2==0; }
    float handstand_pose() const { return handstand_pose_; }
    float punch_pose() const;
    float handstand_lean() const { return handstand_lean_; }
    unsigned handstand_ticks() const { return handstand_ticks_; }
    unsigned handstand_points() const { return handstand_ticks_*120/rate; }
    float handstand_wobble() const { return handstand_ticks_>handstand_warning?
        float(handstand_ticks_-handstand_warning)/(handstand_limit-handstand_warning):0.f; }
    unsigned lap_score() const { return started_?score_-lap_score_start_:0; }
    unsigned last_lap_score() const { return last_lap_score_; }
    unsigned best_lap_score() const { return best_lap_score_; }
    Vec swimmer() const { return swimmer_; }
    float swim_yaw() const { return swim_yaw_; }
    Ski camera_ski() const;
    static constexpr unsigned swim_limit=10*rate,stranded_limit=3*rate,handstand_warning=4*rate,handstand_limit=5*rate;
    static constexpr float handstand_jump_limit=2.2f;

private:
    const Course& course_;
    Model model_;
    unsigned lane_;
    const float power_;
    const unsigned laps_;
    LapTimer lap_timer_;
    Ski ski_;
    WaveField water_;
    std::array<Wake,27> wake_{};
    DolphinEncounter dolphin_{};
    struct Flick { int previous{},first{}; unsigned tick{}; };
    std::array<Flick,2> flicks_{};
    Flick handstand_flick_{};
    struct Stunt { Trick kind{},queued{}; unsigned started{},splash{}; float angle{},end_angle{}; };
    Stunt stunt_{};
    struct Jump { float height{},distance{},rotation{}; unsigned skills{}; };
    Jump jump_{};
    Vec swimmer_{};
    float swim_yaw_{};
    bool started_{},missed_gate_{};
    unsigned countdown_{},next_gate_{},recoveries_{},scene_ticks_{},wake_head_{};
    std::uint64_t time_{};
    unsigned score_{},last_score_{},last_chain_{},score_until_{},wipeouts_{},swim_ticks_{};
    unsigned stranded_ticks_{},blink_ticks_{},handstand_ticks_{},handstand_air_ticks_{},handstand_turn_ticks_{};
    unsigned lap_score_start_{},last_lap_score_{},best_lap_score_{};
    int rock_direction_{},previous_side_action_{},punch_side_{};
    unsigned punch_start_{};
    static constexpr unsigned punch_contact=rate/8,punch_length=rate*3/8,punch_cooldown=rate*4/5;
    float handstand_pose_{},handstand_lean_{},handstand_launch_y_{};
    void reset_ski(const WaveField& waves);
    void read_trick(Input input,Wave water,bool airborne);
    void finish_handstand();
    void begin_trick(Trick kind);
    void land_jump(float surface_pitch,float surface_roll,const WaveField& waves,bool can_swim=true);
    void wipeout(const WaveField& waves);
    void swim(Input input,const WaveField& waves);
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
    Grid(const Course& course,std::span<const Model> models,EventSpeed speed=EventSpeed::entry,unsigned race_laps=Course::race_laps);
    std::span<const Run> pilots() const { return pilots_; }
    void restart();
    void step(std::span<const Input> inputs);
    bool finished() const;
    float seconds() const { return float(ticks_)/Run::rate; }
    const WaveField& water() const { return water_; }
    unsigned winner() const { return finishers_?finish_order_[0]:unsigned(pilots_.size()); }
    unsigned result(unsigned seat) const { return unsigned(pilots_[seat].finished()); }
    unsigned position(unsigned seat) const;
    std::uint32_t digest() const;
    void resume_for_finish_camera(unsigned seat);
    void coast_finish(unsigned seat);
private:
    void resolve_punches();
    const Course& course_;
    WaveField water_;
    std::vector<Run> pilots_;
    std::array<unsigned,capacity> finish_order_{};
    unsigned finishers_{},ticks_{};
};
}
