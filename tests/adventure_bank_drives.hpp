#pragma once
#include "srf/adventure.hpp"

namespace adventure_test {
// Points and elevations are course-local, so edits to the island placement do
// not change which rendered surface each drive starts on.
struct BankDrive {int x,z,y; std::uint16_t yaw;};
inline constexpr std::array<BankDrive,srf::adventure::circuit_count> bank_drives{{
    {-13568,19392,-1344,36123}, // Easy Ride
    {2720,27733,-1152,49152}, // Aqua Tunnel
    {-15616,27691,-2624,16384}, // Sunset Valley
    {19371,19044,16,0}, // Night Owl access verge
    {-18165,-5248,-277,7695}, // King's Forest
    {2112,22379,-3925,0}, // Sea Breeze
    {7435,22272,-128,32768}, // White Land
    {5995,6432,-3040,16384}, // Night Cruise
    {-19406,12365,-3269,64932}, // Lake Side bridge approach
    {14421,6805,-3072,16384}, // Big Ravine
    {-10408,4242,16,0}, // Sky Ramp access verge
    {-13248,-13141,-3029,0}, // Harbor City
    {-11806,-8526,480,62777}, // Ember Mesa
    {5512,15641,-58,16384}, // Kasumi Loop
    {-230,-25626,-459,2023}, // Lunar Outpost
    {8939,25152,-107,21220}, // Cotton Farm
    {-26128,2459,-533,0}, // Toxic Desert ledge
    {17579,-6507,-5589,49152}, // Marine Pipe
    {16789,20192,-1888,49152}, // Port Arena
    {-3243,-13013,-43,57344}, // Novice Bonus Trax
    {-7253,-2688,-43,8192}, // Expert Bonus Trax
    {-2603,-1323,-43,8192}, // Master Bonus Trax
    {-7403,-8043,-43,8192}, // Practice
}};
}
