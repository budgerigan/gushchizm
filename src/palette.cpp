#include "visualizers.hpp"
#include <algorithm>
#include <cmath>
#include <cstdio>

namespace gushchizm {
const Palette& palette(Theme theme,int mode) {
    // Background, lettering, labels, ticks, grid, controls, signal, peaks, overload.
    static constexpr Palette amber{
        0x120f0e,0xffe6b5,0xc0a67e,0x896746,0x34281e,0xffb243,0xffbb4e,0xffe4ad,0xff6945};
    static constexpr Palette phosphor{
        0x081412,0xe3fbe4,0x94bca9,0x4e806d,0x20493c,0x81f1b6,0x81f1b6,0xcaffdc,0xff9a62};
    static constexpr Palette ice{
        0x090f17,0xe4f6ff,0x9db6cc,0x577997,0x1d344c,0x76c7ff,0x80d3ff,0xe2faff,0xff9372};
    static constexpr Palette ivory{
        0x0d1115,0xf4eddb,0xa2adb0,0x637785,0x303c45,0xff9a5c,0xf4eddc,0xfffbef,0xff785c};

    if (theme==Theme::Auto) {
        static constexpr std::array<Theme,views.size()> defaults{
            Theme::Ivory, Theme::Amber, Theme::Phosphor, Theme::Amber,
            Theme::Phosphor, Theme::Ice, Theme::Ivory
        };
        theme=defaults[mode];
    }
    switch (theme) {
        case Theme::Amber: return amber;
        case Theme::Phosphor: return phosphor;
        case Theme::Ice: return ice;
        default: return ivory;
    }
}

int mix(int from,int to,float amount) {
    amount=std::clamp(amount,0.f,1.f);
    int rgb=0;
    for (int shift : {0,8,16}) {
        int a=(from>>shift)&255, b=(to>>shift)&255;
        rgb|=int(a+(b-a)*amount+0.5f)<<shift;
    }
    return rgb;
}
std::string frequency(int bin) {
    int hz=int(std::lround(Analyzer::hz(bin)));
    if (hz<1000) return std::to_string(hz);
    char str[24];
    std::snprintf(str,sizeof(str),"%.1fk",hz/1000.);
    return str;
}
std::string dbLabel(float amplitude) {
    if (amplitude<0.00001f) return "--.- dB";
    char str[24];
    std::snprintf(str,sizeof(str),"%.1f dB",20.0*std::log10(amplitude));
    return str;
}
}
