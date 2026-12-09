#pragma once
#include "srf/world.hpp"
#include <array>
#include <string_view>

namespace race_banner_art {
enum class Theme { caldera, coral };
inline constexpr unsigned tile_width=128;
inline constexpr unsigned width=2*tile_width;
inline constexpr unsigned caldera_height=48,coral_height=56;

inline constexpr unsigned height(Theme theme) {
    return theme==Theme::caldera?caldera_height:coral_height;
}

#include "race_banner_pixels.inc"

inline srf::WorldSprite sprite(Theme theme) {
    const auto rows=theme==Theme::caldera?std::span<const std::string_view>(caldera_pixels):
                                         std::span<const std::string_view>(coral_pixels);
    const auto& palette=theme==Theme::caldera?caldera_palette:coral_palette;
    constexpr std::string_view indices="0123456789abcdef";
    srf::WorldSprite art{};
    art.width=tile_width;
    art.height=2*height(theme);
    art.pixels.resize(art.width*art.height);
    // Stack the left and right halves in the renderer's 128x128 texture slice.
    for(unsigned y=0;y<rows.size();++y)for(unsigned x=0;x<width;++x) {
        const auto color=palette[indices.find(rows[y][x])];
        const auto atlas_y=y+(x/tile_width)*rows.size();
        art.pixels[atlas_y*tile_width+x%tile_width]=0xff000000u|((color&0xff)<<16)|(color&0xff00)|(color>>16);
    }
    return art;
}
}
