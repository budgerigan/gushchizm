#include "visualizers.hpp"
#include <algorithm>
#include <bit>
#include <cmath>
#include <numbers>
#include <string>
#include <vector>

namespace gushchizm {
namespace {
int rounded(float x) { return int(std::lround(x)); }
float unit(float x) { return std::clamp(x,0.f,1.f); }
int margin(int width) { return std::clamp(width/30,1,6); }

// Each terminal cell holds 2 x 4 Braille dots sharing one foreground color.
class Dots {
    struct Tile { unsigned mask=0; int color=0; };
    int w,h;
    std::vector<Tile> cells;
public:
    Dots(int columns,int rows) : w(columns),h(rows),cells(w*h) {}
    void dot(int x,int y,int color) {
        static constexpr unsigned bits[2][4]={{1,2,4,64},{8,16,32,128}};
        if (x<0 || y<0 || x>=w*2 || y>=h*4) return;
        auto& cell=cells[(y/4)*w+x/2];
        // The brighter layer wins at intersections, including the scope grid.
        auto brightness=[](int rgb){return (rgb>>16)+2*((rgb>>8)&255)+(rgb&255);};
        if (!cell.mask || brightness(color)>brightness(cell.color)) cell.color=color;
        cell.mask|=bits[x%2][y%4];
    }
    void line(float x,float y,float endX,float endY,int color) {
        int n=std::max(1,rounded(std::max(std::abs(endX-x),std::abs(endY-y))));
        for (int i=0;i<=n;++i)
            dot(rounded(x+(endX-x)*i/n),rounded(y+(endY-y)*i/n),color);
    }
    void draw(Screen& s,int top) const {
        for (int y=0;y<h;++y) for (int x=0;x<w;++x) {
            const auto& cell=cells[y*w+x];
            if (!cell.mask) continue;
            char32_t glyph=s.ascii ? " .:-+*#%@"[std::popcount(cell.mask)] : 0x2800+cell.mask;
            s.put(x,top+y,glyph,cell.color);
        }
    }
};

// Smooth adjacent frequency bands, tapering the two ends of the ridge.
float ridgeHeight(const Analyzer::Slice& bands,float u) {
    constexpr int last=Analyzer::historyBands-1;
    float total=0;
    for (int i=-4;i<=4;++i) {
        float bin=std::clamp(u*last+i*.84f,0.f,float(last));
        int left=std::min(int(bin),last-1);
        float value=std::lerp(bands[left],bands[left+1],bin-left);
        total+=(5-std::abs(i))*value;
    }
    float taper=std::min(1.f,7*std::min(u,1-u));
    return std::pow(unit((total/25-.205f+.10f*u)*1.62f),1.85f)*taper;
}

void levelMeters(Screen& s,const Analyzer& a,int top,int left,const Palette& p) {
    int right=s.w-margin(s.w);
    int width=right-left-12;
    auto scale=[](float v){return unit(1+20*std::log10(std::max(v,1e-5f))/48);};
    for (int c=0;c<2;++c) {
        s.put(left-3,top+c,c?'R':'L',p.text);
        int fill=rounded(scale(a.level(c))*width);
        int peak=rounded(scale(a.maximum(c))*width);
        for (int i=0;i<width;++i) {
            bool hot=i*8>=width*7;
            int color=hot?p.warning:p.trace;
            if (i>=fill) color=hot ? mix(p.bg,p.warning,.3f) : p.faint;
            if (i+1==peak) color=p.peak;
            char32_t glyph=s.ascii ? (i+1==peak ? '|' : i<fill ? '#' : '.') : U'▌';
            s.put(left+i,top+c,glyph,color);
        }
        s.right(right,top+c,dbLabel(a.level(c)),p.dim);
    }
}

void graticule(Dots& dots,float cx,float cy,float radius,const Palette& p) {
    int steps=8*std::max(5,rounded(radius*.4f));
    for (int i=0;i<steps;++i) {
        float angle=2*std::numbers::pi_v<float>*i/steps;
        float x=std::cos(angle),y=std::sin(angle);
        float tick=radius+(i%(steps/8)==0 ? 2 : 0);
        dots.line(cx+x*radius,cy+y*radius,cx+x*tick,cy+y*tick,p.sub);
        if (i%2==0) dots.dot(rounded(cx+x*radius/2),rounded(cy+y*radius/2),p.faint);
    }
    for (int d=0;d<radius-2;d+=2) for (int r:{-d,d}) {
        dots.dot(rounded(cx+r),rounded(cy),p.faint);
        dots.dot(rounded(cx),rounded(cy+r),p.faint);
        dots.dot(rounded(cx+.7071f*r),rounded(cy+.7071f*r),p.faint);
        dots.dot(rounded(cx+.7071f*r),rounded(cy-.7071f*r),p.faint);
    }
}
}

void ridge(Screen& s,const Analyzer& a,int y,int h,const Palette& p) {
    Dots dots(s.w,h);
    std::vector<int> horizon(2*s.w,4*h);
    const int count=std::clamp(rounded(h*.82f),6,45);
    const int stride=std::min(5,rounded(90.f/count));
    // Lock each row to a slice of audio. The whole surface moves with the
    // analyzer's clock, so a pause also stops the apparent camera motion.
    int phase=a.ticks() ? int((a.ticks()-1)%stride) : 0;
    for (int row=0;row<count;++row) {
        int age=row*stride+phase;
        const auto& bands=a.past(age);
        float z=float(age)/(count*stride);
        float depth=(1-z)/(1+.47f*z);
        float base=h*(1.05f+2.68f*depth);
        float height=h*(.91f+1.32f*depth);
        int start=rounded(s.w*(.48f-.40f*depth));
        int end=2*s.w-1-start;
        int color=mix(p.faint,p.trace,depth);
        int previous=0;
        for (int x=start;x<=end;++x) {
            float u=float(x-start)/(end-start);
            int point=rounded(base-height*ridgeHeight(bands,u));
            if (x==start) previous=point;
            // Draw front to back. Only the portion above the nearer ridges
            // can be seen, so one height per column suffices for occlusion.
            int first=std::min(previous,point),last=std::max(previous,point);
            if (first!=last) {
                if (previous<point) ++first;
                else --last;
            }
            for (int j=first;j<=last && j<horizon[x];++j) dots.dot(x,j,color);
            horizon[x]=std::min(horizon[x],first);
            previous=point;
        }
    }
    dots.draw(s,y);
}

void deck(Screen& s,const Analyzer& a,int y,int h,const Palette& p) {
    int pad=margin(s.w);
    int top=y+(h>=20?2:h>=13?1:0);
    int meters=y+h-2-(h>=16);
    int labels=meters-1-(h>=20?2:h>=12?1:0);
    int rows=labels-top-(h>=18);
    int pitch=std::clamp(3+(s.w-96)/85,3,7);
    int bands=(s.w-2*pad-6)/pitch;
    int left=(s.w-bands*pitch)/2+1;
    int ticks=rows<7 ? 2 : rows<17 ? 4 : 6;
    for (int i=0;i<=ticks;++i) {
        int row=top+rounded(float(i)*(rows-1)/ticks);
        s.right(left-2,row,std::to_string(-60*i/ticks),p.dim);
        s.put(s.w-pad-1,row,U'─',p.sub);
    }
    // The analyzer covers -72 to 0 dB. The deck's first lit segment is -60 dB.
    auto segments=[rows](float v) {
        return std::clamp(1+rounded((v*72-12)*(rows-1)/60),0,rows);
    };
    int dark=mix(p.bg,p.faint,.62f);
    for (int i=0;i<bands;++i) {
        int x=left+i*pitch;
        int fill=segments(a.band(i,bands)),peak=segments(a.band(i,bands,true));
        for (int j=0;j<rows;++j) {
            float t=float(j)/(rows-1);
            int color=dark;
            if (j<fill) color=t>.90f ? p.warning : mix(p.bg,p.trace,.76f+.24f*unit(t/.75f));
            bool held=j+1==peak && peak>fill;
            if (held) color=p.peak;
            char32_t glyph=s.ascii ? (held ? '=' : j<fill ? '#' : '-') : U'▂';
            for (int k=0;k<pitch-1;++k) s.put(x+k,top+rows-1-j,glyph,color);
        }
        if (i%((8+pitch-1)/pitch)==0)
            s.text(x,labels,frequency(Analyzer::edge(i,bands)),p.dim);
    }
    s.text(left-4,labels,"Hz",p.sub);
    levelMeters(s,a,meters,left,p);
}

void oscilloscope(Screen& s,const Analyzer& a,int y,int h,const Palette& p) {
    // All sweeps use one gain so the L/R balance and the fading trace agree.
    float peak=.01f;
    for (const auto& frame:a.trace())
        peak=std::max({peak,std::abs(frame.l),std::abs(frame.r)});
    float gain=std::min(.46f/peak,2.f);
    const int width=s.w-6;
    for (int c=0;c<2;++c) {
        int top=y+c*(h/2), rows=h/2+(c?h%2:0), mid=top+rows/2;
        s.put(1,mid,c?'R':'L',p.trace);
        s.fill(4,mid,width,p.bg,U'─',p.faint);
        for (int x=4;x<4+width;x+=10)
            for (int j=top;j<top+rows;++j) s.put(x,j,j==mid?U'┼':U'·',p.faint);
        // Draw the live sweep last, replacing ghost dots in the same character.
        for (int age=Analyzer::trailLength-1;age>=0;--age) {
            if (age>0 && (s.ascii || a.ticks()<=std::uint64_t(age))) continue;
            const auto& pcm=a.trace(age);
            int color=mix(p.bg,p.trace,age==0?1.f:age==1?.30f:.16f);
            Dots dots(s.w,rows);
            float last=0;
            for (int x=0;x<width*2;++x) {
                auto frame=pcm[x*Analyzer::traceSamples/(width*2)];
                float sample=c?frame.r:frame.l;
                float pos=unit(.5f-sample*gain)*(4*rows-1);
                if (x) dots.line(float(7+x),last,float(8+x),pos,color);
                last=pos;
            }
            dots.draw(s,top);
        }
    }
}

void vectorScope(Screen& s,const Analyzer& a,int y,int h,const Palette& p) {
    Dots dots(s.w,h);
    bool stacked=h>s.w/2;
    float cx=s.w-.5f,cy=2*h-.5f;
    float radius=stacked ? std::min(.82f*s.w,.82f*h) : std::min(.39f*s.w,1.68f*h);
    graticule(dots,cx,cy,radius,p);

    constexpr int samples=Analyzer::traceSamples;
    const auto& pcm=a.trace();
    float peak=.001f;
    for (int i=0;i<samples;++i)
        peak=std::max({peak,std::abs(pcm[i].l),std::abs(pcm[i].r)});
    float gain=std::min(1.f,.48f/peak);
    float lastX=0,lastY=0;
    for (int i=0;i<samples;++i) {
        // Equal gain on sum and difference keeps a hard pan on the diagonals.
        float l=pcm[i].l*gain,r=pcm[i].r*gain;
        float x=cx+(l-r)*radius, v=cy-(l+r)*radius;
        float fade=std::pow(float(i+1)/samples,2.85f);
        if (i) dots.line(lastX,lastY,x,v,mix(p.faint,p.trace,fade));
        lastX=x;lastY=v;
    }
    // Move the two channel scopes above and below the dial in portrait windows.
    int pad=margin(s.w);
    int width=stacked ? s.w-2*pad : s.w/2-pad-rounded(radius/2)-s.w/24;
    int panel=stacked ? h/2-rounded(radius/4)-1 : h;
    int inset=stacked ? 0 : (panel-2)/4;
    int rows=panel-2*inset-2;
    float scale=std::min(4.5f*rows,(2*rows-1)/peak);
    for (int c=0;c<2;++c) {
        int left=c && !stacked ? s.w-pad-width : pad;
        int top=c && stacked ? h-panel : inset;
        int bottom=top+rows+1;
        s.put(left,y+top,c?'R':'L',p.accent);
        s.right(left+width,y+top,dbLabel(a.level(c)),p.dim);
        int spacing=2*std::max(1,width/4);
        for (int i=0;i<width;i+=2)
            s.put(left+i,y+bottom,i%spacing==0?U'┼':U'·',p.sub);
        float mid=2*(top+bottom)+1.5f;
        for (int i=0;i<width*2;++i) {
            int x=2*left+i;
            if (i%3==0) dots.dot(x,rounded(mid),p.sub);
            auto frame=pcm[i*samples/(width*2)];
            float v=mid-scale*(c?frame.r:frame.l);
            if (i) dots.line(float(x-1),lastY,float(x),v,p.trace);
            lastY=v;
        }
    }
    dots.draw(s,y);
}
}
