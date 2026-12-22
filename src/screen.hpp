#pragma once
#include <string>
#include <string_view>
#include <vector>

namespace gushchizm {
// Colours are packed RGB. Only the terminal encoder needs to know its colour depth.
struct Cell {
    char32_t glyph=' ';
    int fg=0xffffff, bg=0;
    bool operator==(const Cell&) const = default;
};
class Screen {
    std::vector<Cell> frame, old;
    bool full=true;
    int background=0;
public:
    int w=0,h=0;
    bool ascii=false, trueColor=true;
    void begin(int columns, int rows);
    void clear(int bg);
    void put(int x,int y,char32_t ch,int fg,int bg=-1);
    void fill(int x,int y,int count,int bg,char32_t ch=' ',int fg=0xffffff);
    int text(int x,int y,std::string_view s,int fg,int bg=-1,int width=-1);
    void right(int end,int y,std::string_view s,int fg,int bg=-1);
    const std::vector<Cell>& cells() const { return frame; }
    std::string flush();
};
}
