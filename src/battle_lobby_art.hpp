#pragma once
#include <algorithm>
#include <array>
#include <cstdint>
#include <span>
#include <string>
#include <string_view>

namespace {
class BattleLobbyArt {
    static constexpr int width=256,height=224;
    static constexpr std::uint32_t night=0xff291917,cloud=0xff4a3035,road=0xff35262a,
        edge=0xff6e5250,cream=0xffc7efff,muted=0xffaba39c,gold=0xff56c9ff,ink=0xff22151e;
    static constexpr std::array colors{gold,0xffe6d44eU,0xffa698fcU,0xff84e895U};
    std::array<std::uint32_t,width*height> pixels_{};

    void rect(int x,int y,int w,int h,std::uint32_t color) {
        for(int row=y;row<y+h;++row)std::fill_n(pixels_.begin()+row*width+x,w,color);
    }

    static constexpr std::uint32_t glyph(char c) {
        // Five three-bit rows per character, stored from top to bottom.
        constexpr std::array<std::uint32_t,26> letters{
            025755,065656,034443,065556,074647,074644,034553,055755,072227,011153,055655,044447,057555,
            057755,025552,065644,025573,065655,034216,072222,055557,055552,055775,055255,055222,071247};
        constexpr std::array<std::uint32_t,10> digits{075557,026227,061247,061216,055711,074316,034656,071222,075757,075311};
        if(c>='A' && c<='Z')return letters[c-'A'];
        if(c>='0' && c<='9')return digits[c-'0'];
        switch(c) {
        case '/':return 011244;
        case '-':return 000700;
        case '\'':return 022000;
        case '+':return 002720;
        case '<':return 012421;
        case '>':return 042124;
        default:return 0;
        }
    }

    static constexpr int glyph_width(char c) {return c=='M' || c=='N' || c=='W'?5:3;}

    void label(int x,int y,std::string_view text,std::uint32_t color,int scale=1) {
        for(char c:text) {
            const int w=glyph_width(c);
            const auto bitmap=c=='W'?0b10001'10001'10101'10101'01010u:
                              c=='M'?0b10001'11011'10101'10001'10001u:
                              c=='N'?0b10001'11001'10101'10011'10001u:glyph(c);
            for(int row=0;row<5;++row)
                for(int col=0;col<w;++col)
                    if(bitmap&(1u<<(5*w-1-row*w-col)))rect(x+col*scale,y+row*scale,scale,scale,color);
            x+=(w+1)*scale;
        }
    }

    void center(int x,int y,std::string_view text,std::uint32_t color,int scale=1) {
        int w=-1;
        for(char c:text)w+=glyph_width(c)+1;
        label(x-w*scale/2,y,text,color,scale);
    }

    void car(int x,int y,std::uint32_t color) {
        rect(x+1,y+15,28,2,ink);
        rect(x+4,y+11,5,5,ink);rect(x+21,y+11,5,5,ink);
        rect(x+6,y+3,17,8,color);rect(x+9,y+1,11,3,color);
        rect(x+10,y+3,9,4,0xff603a20);
        rect(x+3,y+8,24,5,color);rect(x,y+10,30,3,color);
        rect(x+3,y+9,4,2,cream);rect(x+23,y+9,4,2,cream);
        rect(x+11,y+10,8,2,ink);
        rect(x+7,y+13,16,2,edge);
    }

public:
    struct Slot {std::string label;bool ready{};};
    std::span<const std::uint32_t> draw(std::string_view course,std::span<const Slot> seats,
                                        std::string_view cpu_car,int countdown_pixels,std::string_view status,bool confirmed) {
        pixels_.fill(night);
        for(int y=0;y<53;y+=3)rect(0,y,width,1,road);
        for(int y=0;y<12;++y) {
            rect(0,37+y,24+y*4,1,cloud);
            rect(256-24-y*4,37+y,24+y*4,1,cloud);
        }
        for(int x=0;x<width;x+=8) {
            rect(x,48+(x/8%2)*4,8,4,edge);
            rect(x,48+(1-x/8%2)*4,8,4,road);
        }
        car(14,22,colors[1]);car(212,22,colors[2]);
        center(130,20,"BATTLE TRAX",ink,3);
        center(128,17,"BATTLE TRAX",cream,3);
        rect(10,61,236,21,confirmed?gold:edge);rect(11,62,234,19,road);
        if(!confirmed){label(20,69,"<",gold,2);label(230,69,">",gold,2);}
        center(128,67,course,cream,2);

        for(unsigned i=0;i<4;++i) {
            const int x=10+120*int(i%2),y=90+35*int(i/2);
            const bool joined=i<seats.size();
            const auto accent=joined?colors[i]:edge;
            rect(x,y,116,29,accent);rect(x+1,y+1,114,27,joined?cloud:road);
            rect(x+1,y+1,4,27,accent);
            car(x+11,y+6,accent);
            const auto title="P"+std::to_string(i+1)+(!joined?" OPEN":seats[i].ready?" READY":" PICK");
            label(x+48,y+5,title,joined?cream:muted,2);
            label(x+49,y+19,joined?seats[i].label:"PRESS TO JOIN",joined?accent:muted);
        }
        rect(10,162,236,29,edge);rect(11,163,234,27,road);
        center(128,168,status,countdown_pixels?gold:cream,2);
        rect(18,183,220,3,ink);
        rect(18,183,countdown_pixels,3,gold);
        center(66,198,confirmed?"JOIN / READY":"JOIN / LOCK",cream,2);
        center(189,198,"A/START  W/UP",cream,2);
        const std::string footer=seats.empty()?"TAB / X  SOLO VS "+std::string(cpu_car)+"   ESC / B  BACK":
            confirmed?"P1 TRACK BACK  B / BACKSPACE    CAR  S / DOWN":
                      "P1 TRACK  LEFT / RIGHT    CAR  S / DOWN";
        center(128,213,footer,muted);
        return pixels_;
    }
};
}
