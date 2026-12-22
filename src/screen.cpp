#include "screen.hpp"
#include <algorithm>
namespace gushchizm {
namespace {
char32_t getChar(std::string_view& s) {
    auto u=static_cast<unsigned char>(s.front());
    s.remove_prefix(1);
    if (u<128) return u<32 || u==127 ? ' ' : u;
    if (u<194 || u>244) return '?';
    int n=(u<224 ? 1 : u<240 ? 2 : 3);
    char32_t cp=u&((1<<(6-n))-1);
    for (int i=0;i<n;++i) {
        if (s.empty() || (s.front()&192)!=128) return '?';
        cp=(cp<<6)|(s.front()&63);
        s.remove_prefix(1);
    }
    if ((n==2 && cp<2048) || (n==3 && cp<65536) || cp>0x10ffff ||
        (cp>=0xd800 && cp<=0xdfff) || (cp>=0x80 && cp<0xa0)) return '?';
    return cp;
}
void append(std::string& out,char32_t c) {
    if (c<128) { out+=char(c); return; }
    int n=c<2048 ? 1 : c<65536 ? 2 : 3;
    out+=char((n==1?192:n==2?224:240)|(c>>(6*n)));
    while (n--) out+=char(128|((c>>(6*n))&63));
}
int widthOf(char32_t c) {
    if ((c>=0x0300 && c<=0x036f) || (c>=0x200b && c<=0x200f) ||
        (c>=0x202a && c<=0x202e) || (c>=0x2060 && c<=0x206f) ||
        (c>=0xfe00 && c<=0xfe0f) || c==0xfeff) return 0;
    return (c>=0x1100 && c<=0x115f) || (c>=0x2e80 && c<=0xa4cf) ||
           (c>=0xac00 && c<=0xd7a3) || (c>=0xf900 && c<=0xfaff) ||
           (c>=0xff01 && c<=0xff60) || (c>=0x1f300 && c<=0x1faff) ||
           (c>=0x20000 && c<=0x3fffd) ? 2 : 1;
}
char32_t plain(char32_t c) {
    if (c>=0x2500 && c<0x2580) return (c==U'─' || c==U'━')?'-':c==U'│'?'|':'+';
    if (c==U'▰') return '#';
    if (c==U'▔') return '-';
    if (c>=0x2580 && c<0x25a0) return c==U'░'?'.':c==U'▒'?':':'#';
    if (c>=0x2800 && c<0x2900) return '*';
    if (c==U'·') return '.';
    if (c==U'▶' || c==U'►') return '>';
    if (c==U'◆' || c==U'■') return '*';
    if (c==U'…') return '~';
    return c;
}

// Choose the nearer of the xterm colour cube and its fine-grained grey ramp.
// Dark backgrounds and subtle graduations are common in the instrument views.
int indexed(int rgb) {
    auto cube=[](int v) { return v<48 ? 0 : v<115 ? 1 : (v-35)/40; };
    auto value=[](int n) { return n==0 ? 0 : 55+40*n; };
    auto square=[](int x) { return x*x; };
    int r=rgb>>16, g=(rgb>>8)&255, b=rgb&255;
    int ri=cube(r), gi=cube(g), bi=cube(b);
    int grey=std::clamp(((r+g+b)/3-3)/10,0,23);
    int k=grey*10+8;
    int greyError=square(r-k)+square(g-k)+square(b-k);
    int cubeError=square(r-value(ri))+square(g-value(gi))+square(b-value(bi));
    return greyError<cubeError ? 232+grey : 16+ri*36+gi*6+bi;
}
void colorCode(std::string& out,int rgb,bool trueColor) {
    if (!trueColor) { out+="5;"+std::to_string(indexed(rgb)); return; }
    out+="2;"+std::to_string(rgb>>16)+";"+std::to_string((rgb>>8)&255)+";"+std::to_string(rgb&255);
}
}
void Screen::begin(int columns,int rows) {
    columns=std::clamp(columns,1,420);
    rows=std::clamp(rows,1,160);
    full=columns!=w || rows!=h;
    w=columns; h=rows;
    background=0;
    frame.assign(w*h,{});
    if (full) old.resize(w*h);
}
void Screen::clear(int bg) {
    background=bg;
    std::fill(frame.begin(),frame.end(),Cell{' ',0xffffff,bg});
}
void Screen::put(int x,int y,char32_t ch,int fg,int bg) {
    if (x>=0 && x<w && y>=0 && y<h)
        frame[y*w+x]={ascii?plain(ch):ch,fg,bg<0?background:bg};
}
void Screen::fill(int x,int y,int count,int bg,char32_t ch,int fg) {
    for (int i=0;i<count;++i) put(x+i,y,ch,fg,bg);
}
int Screen::text(int x,int y,std::string_view s,int fg,int bg,int width) {
    int end=width<0 ? w : std::min(w,x+width);
    while (!s.empty()) {
        auto c=getChar(s);
        int n=widthOf(c);
        if (!n) continue;
        if (x+n>end || (x+n==end && !s.empty())) {
            if (x<end) put(x++,y,U'…',fg,bg);
            break;
        }
        put(x++,y,c,fg,bg);
        if (n==2) put(x++,y,0,fg,bg);
    }
    return x;
}
void Screen::right(int end,int y,std::string_view s,int fg,int bg) {
    auto temp=s;
    while (!temp.empty()) end-=widthOf(getChar(temp));
    text(end,y,s,fg,bg);
}
std::string Screen::flush() {
    std::string out;
    out.reserve(8192);
    if (full) out+="\x1b[2J";
    int prevFg=-1,prevBg=-1;
    for (int y=0;y<h;++y) {
        int begin=0, end=w;
        auto dirty=[&](int x) {return full || frame[y*w+x]!=old[y*w+x];};
        while (begin<end && !dirty(begin)) ++begin;
        while (end>begin && !dirty(end-1)) --end;
        if (begin==end) continue;
        if (begin && !frame[y*w+begin].glyph) --begin;
        out+="\x1b["+std::to_string(y+1)+";"+std::to_string(begin+1)+"H";
        for (int x=begin;x<end;++x) {
            Cell c=frame[y*w+x];
            if (!c.glyph) continue;
            bool fg=c.fg!=prevFg && c.glyph!=' ', bg=c.bg!=prevBg;
            if (fg || bg) {
                out+="\x1b[";
                if (fg) { out+="38;"; colorCode(out,c.fg,trueColor); prevFg=c.fg; }
                if (fg && bg) out+=';';
                if (bg) { out+="48;"; colorCode(out,c.bg,trueColor); prevBg=c.bg; }
                out+='m';
            }
            append(out,c.glyph);
        }
    }
    old.swap(frame);
    return out;
}
}
