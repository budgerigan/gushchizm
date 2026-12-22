#pragma once
#include <string>
#include <string_view>
#include <vector>

namespace gushchizm {
namespace ink {
constexpr int black=16, base=17, navy=18, slate=24, deep=23, teal=30, dim=66, silver=109,
    white=231, cyan=51, ice=87, aqua=44, green=48, lime=118, yellow=228, gold=220,
    orange=208, red=203, pink=213, blue=75, bluegray=60, grid=236, dark=233;
}
struct Cell {
    char32_t glyph=' ';
    int fg=ink::white, bg=ink::black;
    bool operator==(const Cell&) const = default;
};
class Screen {
    std::vector<Cell> frame, old;
    bool full=true;
public:
    int w=0,h=0;
    bool ascii=false;
    void begin(int columns, int rows);
    void put(int x,int y,char32_t ch,int fg,int bg=ink::black);
    void fill(int x,int y,int count,int bg,char32_t ch=' ',int fg=ink::white);
    int text(int x,int y,std::string_view s,int fg,int bg=ink::black,int width=-1);
    void right(int end,int y,std::string_view s,int fg,int bg=ink::black);
    std::string flush();
};
}
