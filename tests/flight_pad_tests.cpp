#include "srf/flight.hpp"
#include "srf/gamepad.hpp"
#include <SDL3/SDL_gamepad.h>
#include <SDL3/SDL_init.h>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <fstream>
#include <iostream>
#include <stdexcept>

namespace {
void require(bool ok,const char* message) {
    if(!ok)throw std::runtime_error(message);
}
struct VirtualPad {
    SDL_JoystickID id{};
    SDL_Joystick* joystick{};
    VirtualPad() {
        require(SDL_InitSubSystem(SDL_INIT_JOYSTICK),"Initialize SDL joystick");
        SDL_VirtualJoystickDesc descriptor{};
        SDL_INIT_INTERFACE(&descriptor);
        descriptor.type=SDL_JOYSTICK_TYPE_GAMEPAD;
        descriptor.naxes=SDL_GAMEPAD_AXIS_COUNT;
        descriptor.nbuttons=SDL_GAMEPAD_BUTTON_COUNT;
        descriptor.axis_mask=(1u<<SDL_GAMEPAD_AXIS_COUNT)-1;
        descriptor.button_mask=(1u<<SDL_GAMEPAD_BUTTON_COUNT)-1;
        descriptor.name="Tern-7 virtual Xbox controller";
        id=SDL_AttachVirtualJoystick(&descriptor);
        require(id!=0,"Attach virtual Xbox controller");
        joystick=SDL_OpenJoystick(id);
        require(joystick!=nullptr,"Open virtual Xbox controller");
        axis(SDL_GAMEPAD_AXIS_LEFT_TRIGGER,-32768);axis(SDL_GAMEPAD_AXIS_RIGHT_TRIGGER,-32768);
    }
    ~VirtualPad() {
        if(joystick)SDL_CloseJoystick(joystick);
        if(id)SDL_DetachVirtualJoystick(id);
        SDL_QuitSubSystem(SDL_INIT_JOYSTICK);
    }
    void axis(SDL_GamepadAxis channel,Sint16 value) {
        require(SDL_SetJoystickVirtualAxis(joystick,channel,value),"Set virtual axis");
    }
};

Sint16 encoded(float x) { return x==0?0:Sint16(std::lround(24767*x+std::copysign(8000.f,x))); }
}

int main() {
    try {
        using namespace srf::flight;
        VirtualPad pad;
        srf::Gamepad controller({},std::nullopt,pad.id);
        controller.poll_flight(true,false);
        pad.axis(SDL_GAMEPAD_AXIS_RIGHTY,encoded(.5f));
        require(controller.poll_flight(true,false).look_y==0,"Left stick reads right stick");
        require(controller.poll_flight(true,true).look_y>.49f,"Right stick selector failed");
        controller.poll_flight(false,true);
        require(controller.poll_flight(true,true).look_y==0,"Held pitch survived focus loss");
        pad.axis(SDL_GAMEPAD_AXIS_RIGHTY,0);
        controller.poll_flight(true,true);
        pad.axis(SDL_GAMEPAD_AXIS_RIGHT_TRIGGER,32767);
        require(controller.poll(true).requested&0x10,"Xbox RT no longer accelerates in road races");
        const auto shooting=controller.poll_flight(true,false);
        require(shooting.flight_fire && !(shooting.requested&0x10),"Default flight RT must fire without accelerating");
        const auto riding=controller.poll_watercraft(true);
        require((riding.requested&0x10) && !riding.flight_fire,"Default watercraft RT must accelerate without firing");
        pad.axis(SDL_GAMEPAD_AXIS_LEFT_TRIGGER,32767);
        pad.axis(SDL_GAMEPAD_AXIS_LEFTX,encoded(-.6f));
        pad.axis(SDL_GAMEPAD_AXIS_LEFTY,encoded(.55f));
        const auto braking=controller.poll_watercraft(true);
        require((braking.requested&0x40) && braking.look_x<-.59f && braking.look_y>.54f,
            "Watercraft LT brake, steering or weight shift failed");
        pad.axis(SDL_GAMEPAD_AXIS_LEFT_TRIGGER,-32768);
        pad.axis(SDL_GAMEPAD_AXIS_LEFTX,0);
        pad.axis(SDL_GAMEPAD_AXIS_LEFTY,0);
        controller.poll_flight(false,false);
        require(!controller.poll_flight(true,false).flight_fire,"Held fire survived focus loss");
        pad.axis(SDL_GAMEPAD_AXIS_RIGHT_TRIGGER,-32768);
        controller.poll_flight(true,false);
        require(SDL_SetJoystickVirtualButton(pad.joystick,SDL_GAMEPAD_BUTTON_NORTH,true),"Set virtual Xbox Y");
        require(controller.poll_flight(true,false).flight_maneuver && controller.poll_flight(true,false).flight_maneuver,
            "The default Xbox Y maneuver binding must stay active while held");
        require(!controller.poll_watercraft(true).flight_maneuver,"The jet modifier must be ignored on watercraft");
        controller.poll_flight(false,false);
        require(!controller.poll_flight(true,false).flight_maneuver,"The held maneuver modifier survived focus loss");
        require(SDL_SetJoystickVirtualButton(pad.joystick,SDL_GAMEPAD_BUTTON_NORTH,false),"Release virtual Xbox Y");
        controller.poll_flight(true,false);
        for(const auto button:{SDL_GAMEPAD_BUTTON_LEFT_SHOULDER,SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER}) {
            const auto direction=button==SDL_GAMEPAD_BUTTON_LEFT_SHOULDER?-1:1;
            require(SDL_SetJoystickVirtualButton(pad.joystick,button,true),"Press virtual shoulder");
            require(controller.poll_flight(true,false).side_action==direction &&
                    controller.poll_watercraft(true).side_action==direction && controller.poll(true).side_action==0,
                "Shoulders should select their side in air and water modes only");
            require(SDL_SetJoystickVirtualButton(pad.joystick,button,false),"Release virtual shoulder");
        }
        {
            const auto stamp=std::chrono::steady_clock::now().time_since_epoch().count();
            const auto config=std::filesystem::temp_directory_path()/("srf-watercraft-pitch-"+std::to_string(stamp)+".ini");
            struct Cleanup {
                std::filesystem::path path;
                ~Cleanup(){std::error_code error;std::filesystem::remove(path,error);}
            } cleanup{config};
            {std::ofstream file(config);file<<"# watercraft_pitch_axis=righty\n# flight_maneuver=leftshoulder\n# event_left=dpup\n";}
            srf::Gamepad remapped(config,std::nullopt,pad.id);
            remapped.poll_watercraft(true);
            pad.axis(SDL_GAMEPAD_AXIS_RIGHTY,encoded(-.6f));
            require(remapped.poll_watercraft(true).look_y<-.59f,"Remapped watercraft pitch axis did not respond");
            require(remapped.poll_flight(true,false).look_y==0 && remapped.poll(true,true).look_y<-.59f,
                "Watercraft pitch remapping changed flight or road camera input");
            pad.axis(SDL_GAMEPAD_AXIS_RIGHTY,0);
            require(SDL_SetJoystickVirtualButton(pad.joystick,SDL_GAMEPAD_BUTTON_LEFT_SHOULDER,true),"Press virtual Xbox LB");
            require(remapped.poll_flight(true,false).flight_maneuver,"The remapped maneuver modifier did not respond");
            require(SDL_SetJoystickVirtualButton(pad.joystick,SDL_GAMEPAD_BUTTON_LEFT_SHOULDER,false),"Release virtual Xbox LB");
            require(SDL_SetJoystickVirtualButton(pad.joystick,SDL_GAMEPAD_BUTTON_DPAD_UP,true),"Press remapped side action");
            require(remapped.poll_flight(true,false).side_action==-1 && remapped.poll_watercraft(true).side_action==-1,
                "Remapping side actions should apply to air and water modes");
            require(SDL_SetJoystickVirtualButton(pad.joystick,SDL_GAMEPAD_BUTTON_DPAD_UP,false),"Release remapped side action");
            {std::ofstream file(config);file<<"accelerate=y\n";}
            srf::Gamepad legacy(config,std::nullopt,pad.id);
            legacy.poll_flight(true,false);
            require(SDL_SetJoystickVirtualButton(pad.joystick,SDL_GAMEPAD_BUTTON_NORTH,true),"Press virtual Xbox Y again");
            const auto prior=legacy.poll_flight(true,false);
            require((prior.requested&0x10) && !prior.flight_maneuver,"The default modifier must preserve a legacy Y remap");
            require(SDL_SetJoystickVirtualButton(pad.joystick,SDL_GAMEPAD_BUTTON_NORTH,false),"Release virtual Xbox Y again");
            require(SDL_SetJoystickVirtualButton(pad.joystick,SDL_GAMEPAD_BUTTON_LEFT_SHOULDER,true),"Press virtual fallback LB");
            require(legacy.poll_flight(true,false).flight_maneuver,"The legacy profile did not fall back to LB");
            require(SDL_SetJoystickVirtualButton(pad.joystick,SDL_GAMEPAD_BUTTON_LEFT_SHOULDER,false),"Release virtual fallback LB");
        }
        controller.poll_flight(true,false);
        const Course course;
        Run run(course);
        float peak_speed=0;
        for(unsigned i=0;i<Run::rate*140 && !run.finished();++i) {
            const auto planned=reference_input(course,run,false,true);
            pad.axis(SDL_GAMEPAD_AXIS_LEFTX,encoded(planned.turn));
            pad.axis(SDL_GAMEPAD_AXIS_LEFTY,encoded(planned.climb));
            pad.axis(SDL_GAMEPAD_AXIS_LEFT_TRIGGER,planned.brake?32767:-32768);
            require(SDL_SetJoystickVirtualButton(pad.joystick,SDL_GAMEPAD_BUTTON_WEST,planned.boost),"Set virtual Xbox X button");
            const auto input=controller.poll_flight(true,false);
            run.step({input.look_x,input.look_y,bool(input.requested&0x10),bool(input.requested&0x40),
                bool(input.requested&0x400),input.restart});
            peak_speed=std::max(peak_speed,run.craft().speed);
            require(run.recoveries()==0,"Virtual Xbox lap hit terrain");
        }
        require(run.finished(),"Virtual Xbox did not clear all gates");
        require(peak_speed>305,"Virtual Xbox boost did not reach the boosted speed range");
        std::cout<<"Virtual Xbox lap: "<<double(run.time_ticks())/Run::rate<<" seconds\n";
        return 0;
    }catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
}
