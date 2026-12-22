#pragma once
#include "analyzer.hpp"
#include "screen.hpp"
#include <array>
#include <string_view>

namespace gushchizm {
inline constexpr std::array<std::string_view,7> views{
    "ridge", "deck", "vector", "spectrum", "scope", "history", "split"
};
enum class Theme { Auto, Amber, Phosphor, Ice, Ivory };
inline constexpr std::array<std::string_view,5> themes{
    "auto", "amber", "phosphor", "ice", "ivory"
};
struct Palette {
    int bg, text, dim, sub, faint, accent, trace, peak, warning;
};
const Palette& palette(Theme theme,int mode);
int mix(int from,int to,float amount);
std::string frequency(int bin);
std::string dbLabel(float amplitude);

void ridge(Screen&,const Analyzer&,int y,int h,const Palette&);
void deck(Screen&,const Analyzer&,int y,int h,const Palette&);
void oscilloscope(Screen&,const Analyzer&,int y,int h,const Palette&);
void vectorScope(Screen&,const Analyzer&,int y,int h,const Palette&);
}
