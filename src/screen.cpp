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
}
void Screen::begin(int columns,int rows) {
    columns=std::clamp(columns,1,420);
    rows=std::clamp(rows,1,160);
    full=columns!=w || rows!=h;
    w=columns; h=rows;
    frame.assign(w*h,{});
    if (full) old.resize(w*h);
}
void Screen::put(int x,int y,char32_t ch,int fg,int bg) {
    if (x>=0 && x<w && y>=0 && y<h)
        frame[y*w+x]={ascii?plain(ch):ch,fg,bg};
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
                if (fg) { out+="38;5;"+std::to_string(c.fg); prevFg=c.fg; }
                if (fg && bg) out+=';';
                if (bg) { out+="48;5;"+std::to_string(c.bg); prevBg=c.bg; }
                out+='m';
            }
            append(out,c.glyph);
        }
    }
    old.swap(frame);
    return out;
}
}
