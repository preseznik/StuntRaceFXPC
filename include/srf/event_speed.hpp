#pragma once

namespace srf {

enum class EventSpeed { entry, sport, pro };

constexpr float event_power(EventSpeed speed) {
    switch(speed) {
    case EventSpeed::sport: return 1.08f;
    case EventSpeed::pro: return 1.17f;
    default: return 1.f;
    }
}

}
