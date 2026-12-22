#include "ui.hpp"
#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <cstdio>

namespace gushchizm {
std::string utf(const fs::path& path) {
    auto u=path.u8string();
    return {reinterpret_cast<const char*>(u.data()),u.size()};
}
std::string format(const fs::path& path) {
    if (path.empty()) return "SYNTH";
    auto ext=utf(path.extension());
    if (!ext.empty()) ext.erase(0,1);
    for (auto& ch:ext) ch=char(std::toupper(static_cast<unsigned char>(ch)));
    return ext;
}
namespace {
using namespace ink;
std::string two(int n) {return (n<10?"0":"")+std::to_string(n);}
std::string clockText(Frames frames) {
    int t=int(frames/Rate);
    return two(t/60)+":"+two(t%60);
}
std::string real(double d) {
    char out[32];
    std::snprintf(out,sizeof(out),"%.1f",d);
    return out;
}
std::string name(const fs::path& p) {return p.empty()?"Midnight Bus":utf(p.filename());}

void title(Screen& s,const State& v) {
    s.fill(0,0,s.w,aqua);
    int x=s.text(0,0," ░▒▓ gushchizm ",black,aqua);
    x=s.text(x,0," 1.0 ",ice,deep);
    std::string mode=v.panel==Panel::Files?"FILES":v.panel==Panel::Help?"HELP":
                     v.panel==Panel::Queue?"QUEUE":"PLAYER";
    const std::string badge=v.noDevice ? " NO DEVICE   T RETRY " :
                            v.silent ? " SILENT MODE " : mode+"  ";
    constexpr std::string_view tagline="TERMINAL MUSIC PLAYER";
    const int reserved=int(badge.size())+(v.noDevice || v.silent ? 0 : 5);
    if (x+int(tagline.size())+3+reserved<=s.w)
        s.text(x+1,0,tagline,black,aqua);
    if (v.silent || v.noDevice) s.right(s.w,0,badge,black,v.noDevice?orange:yellow);
    else s.right(s.w-2,0,badge+"▓▒░",black,aqua);
}
void nowPlaying(Screen& s,const State& v) {
    const auto& p=v.player;
    const auto& i=p.info;
    const auto& path=v.queue[v.index];
    const bool fail=!p.error.empty();
    std::string flag=fail?" ERROR ":v.stopped?" STOP  ":p.paused?" PAUSE ":!p.ready?" LOAD  ":" PLAY  ";
    s.text(1,1,flag,black,fail?red:p.paused||v.stopped?gold:green);
    auto times=clockText(p.position)+" / "+(i.duration?clockText(i.duration):"--:--");
    auto track=i.title.empty()?name(path):i.title;
    s.text(9,1,track,white,black,s.w-11-int(times.size()));
    s.right(s.w-1,1,times,yellow);
    std::string meta=two(v.index+1)+"/"+two(int(v.queue.size()))+"  "+format(path);
    if (p.ready && s.w>=69) {
        auto rate=i.sourceRate%1000 ? real(i.sourceRate/1000.) : std::to_string(i.sourceRate/1000);
        meta+="  "+rate+" kHz  "+(i.channels==1?"MONO":i.channels==2?"STEREO":std::to_string(i.channels)+" CH");
    }
    s.text(1,2,meta,ice);
    auto repeat=v.repeat==Repeat::One?"ONE":v.repeat==Repeat::All?"ALL":"OFF";
    std::string control=std::string("RPT ")+repeat+"   "+(v.muted?"MUTED":"VOL "+std::to_string(v.volume)+"%");
    s.right(s.w-1,2,control,silver);
    const int start=int(meta.size())+3;
    s.text(start,2,i.artist,gold,black,std::max(0,s.w-start-int(control.size())-3));
    int n=s.w-2;
    int pos=i.duration ? int(std::min(1.0,double(p.position)/i.duration)*(n-1)) : 0;
    s.fill(1,3,n,black,U'─',bluegray);
    s.fill(1,3,pos,black,U'━',aqua);
    s.put(1+pos,3,U'◆',white);
}

int barColor(float t) {
    if (t>0.88f) return red;
    if (t>0.76f) return orange;
    if (t>0.65f) return gold;
    if (t>0.53f) return lime;
    if (t>0.35f) return green;
    if (t>0.16f) return aqua;
    return 32;
}
std::string hz(int bin) {
    int freq=int(std::round(Analyzer::hz(bin)));
    return freq<1000 ? std::to_string(freq) : (freq%1000<50 ?
           std::to_string(freq/1000) : real(freq/1000.0))+"k";
}
void spectrum(Screen& s,const Analyzer& a,int y,int h) {
    const int barW=s.w>=112?2:1, step=barW+1;
    const int n=(s.w-8)/step;
    const int left=5+(s.w-6-step*n)/2;
    const int rows=h-1;
    for (int d=0;d<72;d+=12) {
        int f=y+int(std::round(rows*d/72.f));
        if ((rows<4 && d%36) || (rows>=4 && rows<9 && d%24)) continue;
        s.right(4,f,d?"-"+std::to_string(d):"0",dim);
        for (int x=left;x<left+n*step;x+=step) s.put(x,f,U'·',grid);
    }
    int last=-10;
    for (int i=0;i<n;++i) {
        int x=left+i*step;
        float value=a.band(i,n), peak=a.band(i,n,true);
        int height=int(std::lround(value*rows*8.f));
        for (int j=0;j<rows;++j) {
            int sub=std::clamp(height-j*8,0,8);
            float ratio=(j+0.5f)/rows;
            if (sub) for (int dx=0;dx<barW;++dx)
                s.put(x+dx,y+rows-1-j,0x2580+sub,barColor(ratio));
        }
        int peakY=std::min(rows-1,int(peak*rows));
        if (peak>0.028f && peakY*8>=height)
            for (int dx=0;dx<barW;++dx) s.put(x+dx,y+rows-1-peakY,U'▔',peak>.75f?yellow:ice);
        if (x-last>=9 && x+5<s.w) {
            auto label=hz(Analyzer::edge(i,n));
            s.text(x,y+rows,label,silver);
            last=x;
        }
    }
    s.text(2,y+rows,"Hz",dim);
}

void oscilloscope(Screen& s,const Analyzer& a,int y,int h) {
    constexpr int samples=960;
    const auto* pcm=a.scope(samples);
    const int w=s.w-6;
    float peak=0.0f;
    for (int i=0;i<samples;++i)
        peak=std::max({peak,std::abs(pcm[i].l),std::abs(pcm[i].r)});
    // One scale for both channels preserves their relative amplitude.
    const float gain=std::clamp(0.46f/std::max(peak,0.01f),0.46f,2.0f);
    static constexpr int masks[2][4]={{1,2,4,64},{8,16,32,128}};
    for (int c=0;c<2;++c) {
        int top=y+c*(h/2), rows=h/2+(c?h%2:0);
        int mid=top+rows/2;
        const int color=c?gold:cyan;
        s.put(1,mid,c?'R':'L',color);
        for (int i=0;i<w;++i) {
            s.put(4+i,mid,U'─',grid);
            if (i%10==0) for (int k=0;k<rows;++k) s.put(4+i,top+k,k==mid-top?U'┼':U'·',bluegray);
        }
        std::vector<unsigned char> cells(w*rows,0);
        int last=0;
        for (int x=0;x<w*2;++x) {
            auto frame=pcm[x*samples/(w*2)];
            float value=c?frame.r:frame.l;
            int pixel=std::clamp(int((0.5f-value*gain)*(4*rows-1)+0.5f),0,4*rows-1);
            if (x==0) last=pixel;
            for (int j=std::min(last,pixel);j<=std::max(last,pixel);++j)
                cells[(j/4)*w+x/2]|=masks[x%2][j%4];
            last=pixel;
        }
        for (int j=0;j<rows;++j) for (int x=0;x<w;++x) {
            int dot=cells[j*w+x];
            if (dot) s.put(4+x,top+j,0x2800+dot,color);
        }
    }
}
int heat(float level) {
    static constexpr int colors[]={16,17,18,19,20,26,32,38,44,50,48,82,154,226,220,214,208,202,196,203,213,225,231};
    return colors[std::clamp(int(level*25),0,22)];
}
void history(Screen& s,const Analyzer& a,int y,int h) {
    int w=s.w-9;
    for (int row=0;row<h;++row) {
        auto index=[&](int half){return (2*h-2*row-half)*Analyzer::historyBands/(2*h);};
        if (!(row%3) || row==h-1) {
            int band=index(row==h-1?2:0);
            s.right(6,y+row,hz(Analyzer::edge(band,Analyzer::historyBands)),silver);
        }
        for (int x=0;x<w;++x) {
            auto& slice=a.past(w-1-x);
            auto intensity=[&](int half){
                int first=std::min(index(half+1),Analyzer::historyBands-1);
                int end=std::max(first+1,index(half));
                return *std::max_element(slice.begin()+first,slice.begin()+end);
            };
            auto top=intensity(0), bottom=intensity(1);
            if (s.ascii) s.put(7+x,y+row," .:-=+#%@"[std::clamp(int(9*std::max(top,bottom)),0,8)],heat(std::max(top,bottom)));
            else s.put(7+x,y+row,U'▀',heat(top),heat(bottom));
        }
    }
}
void meters(Screen& s,const Analyzer& a,int y) {
    int n=s.w-15;
    auto db=[](float v){return 20*std::log10(std::max(v,0.00001f));};
    for (int c=0;c<2;++c) {
        s.put(1,y+c,c?'R':'L',c?gold:ice);
        float val=db(a.level(c)), peak=db(a.maximum(c));
        int pos=std::clamp(int((peak+48)*n/48),0,n-1);
        for (int j=0;j<n;++j) {
            float t=(j+0.5f)/n;
            int color=t<0.72f?green:t<0.9f?gold:red;
            s.put(3+j,y+c,t<1.f+val/48.f?U'▰':U'·',t<1.f+val/48.f?color:grid);
        }
        if (peak>-48) s.put(3+pos,y+c,U'▌',white);
        s.right(s.w-1,y+c,val<=-99?"--.- dB":real(val)+" dB",silver);
    }
}
void player(Screen& s,const State& v,const Analyzer& a) {
    nowPlaying(s,v);
    int line=4;
    s.fill(0,line,s.w,deep);
    const char* labels[]={"1 SPECTRUM","2 OSCILLOSCOPE","3 HISTORY","4 SPLIT"};
    int x=1;
    for (int i=0;i<4;++i) {
        int bg=i==v.mode?ice:deep;
        std::string label=s.w<56 ? std::string(labels[i]) : " "+std::string(labels[i])+" ";
        x=s.text(x,line,label,i==v.mode?black:silver,bg)+1;
    }
    const char* stats[]={"4096 FFT  /  -72 dB","L + R  /  20 ms","20 kHz  /  LIVE","FFT  /  L + R"};
    if (s.w>=76) s.right(s.w-2,line,v.player.paused?"HOLD":stats[v.mode],ice,deep);
    const int h=s.h-10;
    if (v.mode==0) spectrum(s,a,5,h);
    else if (v.mode==1) oscilloscope(s,a,5,h);
    else if (v.mode==2) history(s,a,5,h);
    else {
        const int timeRows=std::max(2,2*((h+1)/5));
        oscilloscope(s,a,5,timeRows);
        spectrum(s,a,5+timeRows,h-timeRows);
    }
    s.fill(1,s.h-5,s.w-2,black,U'─',bluegray);
    meters(s,a,s.h-4);
}
void list(Screen& s,const State& v) {
    bool files=v.panel==Panel::Files;
    int n=files?int(v.files.size()):int(v.queue.size());
    int cur=files?v.cursor:v.selected;
    s.text(1,1,files?"FILES":"QUEUE",yellow);
    std::string count=n?std::to_string(cur+1)+" / "+std::to_string(n):"0 / 0";
    s.right(s.w-1,1,count,ice);
    s.text(8,1,files?utf(v.folder):"Playback order",white,black,s.w-int(count.size())-11);
    s.fill(0,2,s.w,deep);
    s.text(1,2," NO.   NAME",ice,deep);
    s.right(s.w-2,2,files?"FORMAT      SIZE":"FORMAT",ice,deep);
    int rows=s.h-6;
    int first=std::clamp(cur-rows/2,0,std::max(0,n-rows));
    if (!n) s.text(2,4,"No music here. Press D for the demo.",silver);
    for (int row=0;row<rows && first+row<n;++row) {
        int i=first+row,y=row+3;
        const auto& p=files?v.files[i].file:v.queue[i];
        bool dir=files && v.files[i].directory;
        bool active=v.hasTrack() && v.queue[v.index]==p && (files || i==v.index);
        bool sel=i==cur;
        int bg=sel?aqua:black, fg=sel?black:active?green:dir?ice:white;
        s.fill(0,y,s.w,bg);
        if (active) s.put(1,y,U'►',fg,bg);
        else s.right(5,y,two(i+1),sel?black:dim,bg);
        std::string label=dir && p==v.folder.parent_path()?"../":name(p)+(dir?"/":"");
        s.text(8,y,label,fg,bg,s.w-(files?28:18));
        s.right(s.w-(files?12:2),y,dir?"<DIR>":format(p),sel?black:dir?aqua:gold,bg);
        if (files && !dir) s.right(s.w-2,y,real(v.files[i].bytes/1048576.)+" M",sel?black:silver,bg);
    }
    s.fill(0,s.h-3,s.w,deep);
    s.text(1,s.h-3,v.hasTrack()?"Now    "+name(v.queue[v.index]):"Ready  /  WAV   MP3   FLAC",ice,deep,s.w-2);
}
void help(Screen& s) {
    s.text(2,2,"KEYBOARD",yellow);
    const char* rows[][2]={
        {"Space","Pause or resume, restart after the last track"},
        {"Left / Right","Seek 5 seconds back or forward"},
        {"Up / Down   + / -","Volume in 5% steps"},
        {"N / P   Home","Next / previous track, restart current"},
        {"M    R","Mute, repeat off / all / one"},
        {"1  2  3  4    V","Spectrum, scope, history, split, cycle"},
        {"F    Tab","File selector, playback queue"},
        {"Enter   Backspace","Play selection or open folder, parent folder"},
        {"PgUp / PgDn","Move through files or queue"},
        {"D    T","Start demo, reconnect audio device"},
        {"Esc    ?    Q","Back, toggle this help, quit"}
    };
    for (int i=0;i<11 && i+4<s.h-2;++i) {
        s.text(2,4+i,rows[i][0],ice);
        s.text(22,4+i,rows[i][1],white,black,s.w-23);
    }
    if (s.h>=21) {
        s.fill(2,16,s.w-4,black,U'─',bluegray);
        s.text(2,17,"gushchizm  /  48 kHz stereo   ·   Hann window   ·   4096-point FFT",dim);
    }
}

void footer(Screen& s,const State& v) {
    int y=s.h-1;
    s.fill(0,y,s.w,slate);
    int x=0;
    auto key=[&](std::string k,std::string label) {
        if (x+int(k.size()+label.size())+3>s.w) return;
        x=s.text(x,y," "+k+" ",black,ice);
        x=s.text(x,y," "+label+" ",white,slate);
    };
    switch (v.panel) {
        case Panel::Files: key("Enter","Open"); key("BS","Parent"); key("D","Demo"); key("Esc","Back");break;
        case Panel::Queue: key("Enter","Play");key("Tab","Back");key("F","Files");break;
        case Panel::Help: key("Esc","Back");break;
        case Panel::Player: key("Space",v.stopped?"Replay":v.player.paused?"Play":"Pause"); key("P/N","Track"); key("F","Files"); key("Tab","Queue"); break;
    }
    if (v.panel!=Panel::Help) key("?","Help");
    key("Q","Quit");
    if (!v.notice.empty()) s.text(1,y-1,v.notice,orange,black,s.w-2);
    else if (v.panel==Panel::Player && !v.player.error.empty())
        s.text(1,y-1,v.player.error,red,black,s.w-2);
    else if (v.panel==Panel::Player)
        s.text(1,y-1,v.stopped?"Queue finished. Press Space to restart.":
           "Left/Right  Seek 5s     +/-  Volume     M  Mute     R  Repeat",dim,black,s.w-2);
}
}
void paint(Screen& s,const State& v,const Analyzer& a) {
    if (s.w<52 || s.h<17) {
        s.text(0,0,"gushchizm  /  Resize to 52 x 17",ice);
        s.text(0,1,"Q  Quit",white);
        return;
    }
    title(s,v);
    if (v.panel==Panel::Help) help(s);
    else if (v.panel==Panel::Player && v.hasTrack()) player(s,v,a);
    else list(s,v);
    footer(s,v);
}
}
