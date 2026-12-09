#pragma once

namespace srf {

enum class EventSpeed { entry, sport, pro };

constexpr float event_power(EventSpeed speed) {
    constexpr float speed_increase=1.30f;
    switch(speed) {
    case EventSpeed::sport: return speed_increase*1.08f;
    case EventSpeed::pro: return speed_increase*1.17f;
    default: return speed_increase;
    }
}

}
