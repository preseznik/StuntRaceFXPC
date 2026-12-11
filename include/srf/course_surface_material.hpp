#pragma once
#include "srf/custom_content.hpp"

namespace srf {
constexpr bool is_crest(unsigned descriptor) {
    return descriptor==0xed94 || descriptor==0xede8;
}
constexpr bool asphalt_material(unsigned descriptor,unsigned material) {
    if(is_crest(descriptor))return material>=0x2a && material<=0x2e;
    return material==0x2c || material==0x2d;
}
constexpr bool graded_road(unsigned opcode,unsigned material) {
    return opcode==2 && material>=0x2a && material<=0x2f;
}
constexpr bool forest_bridge_surface(unsigned descriptor,unsigned material) {
    if(descriptor==0xfa0c)return material==0xc9; // moving plank tops
    return (descriptor==0xc1b8 || descriptor==0xc1d4) && (material==0x62 || material==0x63);
}
constexpr bool sea_breeze_road(unsigned opcode,unsigned material) {
    return graded_road(opcode,material) || (opcode==2 && material==0x29);
}
constexpr bool aqua_tunnel_rib(unsigned descriptor) {
    return descriptor==0xd46c || descriptor==0xd450 || descriptor==0xeffc;
}
constexpr bool aqua_driving_surface(unsigned descriptor,unsigned opcode,unsigned material) {
    if(opcode!=2)return false;
    // The submerged arches use the regular road palette on their ceilings.
    // Narrow deck ribs and the two solid floor sections carry different indices.
    if(aqua_tunnel_rib(descriptor))return material==0x73 || material==0xde;
    return material>=0x29 && material<=0x2f;
}
inline bool driving_surface(srf::CourseId course,const srf::WorldInstance& instance,unsigned material) {
    switch(course) {
    case srf::CourseId::lunar_outpost:return instance.visual_descriptor==srf::lunar_road;
    case srf::CourseId::kasumi_loop:return instance.visual_descriptor==srf::city_road && (material==0x2a || material==3 || material==9);
    case srf::CourseId::ember_mesa:return instance.visual_descriptor==srf::mesa_road && (material==2 || material==0x2a || material==3 || material==5);
    case srf::CourseId::big_ravine:
        if(instance.visual_descriptor==0xe368)return material==0xc9; // moving plank tops
        if((instance.visual_descriptor==0xf0f8 || instance.visual_descriptor==0xf114) &&
           (material==0x89 || material==0x8a))return true; // gravel hairpins
        if(instance.visual_descriptor==0xc068 || instance.visual_descriptor==0xc084)return material==0x2c || material==0x2d;
        return graded_road(instance.opcode,material);
    case srf::CourseId::harbor_city:
        if(material==0xdf)return true; // submerged roadbed
        [[fallthrough]];
    case srf::CourseId::sea_breeze:
        return sea_breeze_road(instance.opcode,material);
    case srf::CourseId::kings_forest:
        return forest_bridge_surface(instance.visual_descriptor,material) || graded_road(instance.opcode,material);
    case srf::CourseId::lake_side:
        if(instance.visual_descriptor==0xc404)return material==0xd7; // textured deck tops
        [[fallthrough]];
    case srf::CourseId::sky_ramp:
    case srf::CourseId::white_land:
    case srf::CourseId::night_cruise:
    case srf::CourseId::night_owl:
    case srf::CourseId::sunset_valley:
        return graded_road(instance.opcode,material);
    case srf::CourseId::aqua_tunnel:
        return aqua_driving_surface(instance.visual_descriptor,instance.opcode,material);
    default:
        return asphalt_material(instance.visual_descriptor,material);
    }
}
}
