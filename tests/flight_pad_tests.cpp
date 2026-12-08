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
        {
            const auto stamp=std::chrono::steady_clock::now().time_since_epoch().count();
            const auto config=std::filesystem::temp_directory_path()/("srf-watercraft-pitch-"+std::to_string(stamp)+".ini");
            struct Cleanup {
                std::filesystem::path path;
                ~Cleanup(){std::error_code error;std::filesystem::remove(path,error);}
            } cleanup{config};
            {std::ofstream file(config);file<<"# watercraft_pitch_axis=righty\n";}
            srf::Gamepad remapped(config,std::nullopt,pad.id);
            remapped.poll_watercraft(true);
            pad.axis(SDL_GAMEPAD_AXIS_RIGHTY,encoded(-.6f));
            require(remapped.poll_watercraft(true).look_y<-.59f,"Remapped watercraft pitch axis did not respond");
            require(remapped.poll_flight(true,false).look_y==0 && remapped.poll(true,true).look_y<-.59f,
                "Watercraft pitch remapping changed flight or road camera input");
            pad.axis(SDL_GAMEPAD_AXIS_RIGHTY,0);
        }
        controller.poll_flight(true,false);
        const Course course;
        Run run(course);
        float peak_speed=0;
        for(unsigned i=0;i<Run::rate*140 && !run.finished();++i) {
            const auto planned=reference_input(course,run,false,true);
            pad.axis(SDL_GAMEPAD_AXIS_LEFTX,encoded(planned.turn));
            pad.axis(SDL_GAMEPAD_AXIS_LEFTY,encoded(planned.climb));
            require(SDL_SetJoystickVirtualButton(pad.joystick,SDL_GAMEPAD_BUTTON_WEST,planned.boost),"Set virtual Xbox X button");
            const auto input=controller.poll_flight(true,false);
            run.step({input.look_x,input.look_y,bool(input.requested&0x10),bool(input.requested&0x40),
                bool(input.requested&0x400),input.restart});
            peak_speed=std::max(peak_speed,run.craft().speed);
            require(run.recoveries()==0,"Virtual Xbox lap hit terrain");
        }
        require(run.finished(),"Virtual Xbox did not clear all gates");
        require(peak_speed>235,"Virtual Xbox boost did not reach the boosted speed range");
        std::cout<<"Virtual Xbox lap: "<<double(run.time_ticks())/Run::rate<<" seconds\n";
        return 0;
    }catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
}
