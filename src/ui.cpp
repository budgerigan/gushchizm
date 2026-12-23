#include "ui.hpp"
#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <cstdio>

namespace gushchizm {
namespace {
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

void wordmark(Screen& s,int x,int y,const Palette& p) {
    s.text(x,y,"▂▄▆",p.accent);
    s.text(x+4,y,"gushchizm",p.text);
}

void nowPlaying(Screen& s,const State& v,const Palette& p,int pad) {
    const auto& player=v.player;
    const auto& info=player.info;
    int right=s.w-pad;
    auto elapsed=clockText(player.position);
    auto duration=info.duration?clockText(info.duration):"--:--";
    int clockX=right-int(elapsed.size()+duration.size())-3;
    int edge=clockX-2;
    wordmark(s,pad,1,p);
    int x=pad+(s.w<80?15:19);
    std::string flag=!player.error.empty()?"ERROR":v.stopped?"STOP":player.paused?"PAUSE":
                     !player.ready?"LOAD":v.muted?"MUTE":"";
    if (!flag.empty()) x=s.text(x,1,flag,p.accent)+1;
    auto track=info.title.empty()?name(v.queue[v.index]):info.title;
    x=s.text(x,1,track,p.text,p.bg,edge-x);
    if (!info.artist.empty() && edge-x>=10) {
        s.put(x+2,1,U'·',p.sub);
        s.text(x+5,1,info.artist,p.dim,p.bg,edge-x-5);
    }
    s.text(clockX,1,elapsed,p.text);
    s.right(right,1," / "+duration,p.dim);
    int width=right-pad;
    int pos=info.duration ? int(std::lround(std::min(1.0,double(player.position)/info.duration)*(width-1))) : 0;
    s.fill(pad,2,width,p.bg,U'─',p.faint);
    s.fill(pad,2,pos,p.bg,U'─',p.accent);
    s.put(pad+pos,2,U'◆',p.accent);
}

void controls(Screen& s,const State& v,const Palette& p,int pad) {
    const int row=s.h-2, right=s.w-pad;
    s.fill(pad,row-1,s.w-2*pad,p.bg,U'─',p.faint);
    const char* labels[]={"RIDGE","DECK","VECTOR","SPECTRUM","SCOPE","HISTORY","SPLIT"};
    int first=v.mode<3 ? 0 : 3, end=first==0?3:7;
    int x=pad;
    if (s.w<74) { first=v.mode; end=first+1; }
    for (int i=first;i<end;++i) {
        s.put(x,row,'1'+i,i==v.mode?p.accent:p.sub);
        x=s.text(x+2,row,labels[i],i==v.mode?p.text:p.sub)+(s.w>=90?4:2);
    }
    if (s.w<74) x=s.text(x,row,"V Next",p.sub)+2;
    s.right(right,row,"? Help",p.dim);
    int r=right-8;
    auto tag=[&](std::string_view text,int color) {
        if (r-int(text.size())<x) return;
        s.right(r,row,text,color);
        r-=int(text.size())+3;
    };
    if (v.noDevice) tag("NO DEVICE  T Retry",p.warning);
    else if (v.silent) tag("SILENT",p.dim);
    if (v.repeat!=Repeat::Off) tag(v.repeat==Repeat::One?"RPT 1":"RPT ALL",p.accent);
    if (v.muted) tag("MUTED",p.accent);
    else if (r-x>=14) {
        s.text(r-14,row,"VOL",p.dim);
        for (int i=0;i<10;++i) s.put(r-10+i,row,U'▎',i*10<v.volume?p.accent:p.faint);
        r-=17;
    } else tag(std::to_string(v.volume)+"%",p.dim);
    if (v.theme!=Theme::Auto) tag(themes[static_cast<int>(v.theme)],p.accent);
    const auto& i=v.player.info;
    if (v.player.ready) {
        tag(i.channels==1?"MONO":i.channels==2?"STEREO":std::to_string(i.channels)+" CH",p.dim);
        auto rate=i.sourceRate%1000 ? real(i.sourceRate/1000.) : std::to_string(i.sourceRate/1000);
        tag(rate+" kHz",p.dim);
    }
    tag("L Drives",p.dim);
}

void spectrum(Screen& s,const Analyzer& a,int y,int h,const Palette& p) {
    const int barW=s.w>=112?2:1, step=barW+1;
    const int n=(s.w-8)/step;
    const int left=5+(s.w-6-step*n)/2;
    const int rows=h-1;
    for (int d=0;d<72;d+=12) {
        int f=y+int(std::round(rows*d/72.f));
        if ((rows<4 && d%36) || (rows>=4 && rows<9 && d%24)) continue;
        s.right(4,f,d?"-"+std::to_string(d):"0",p.sub);
        for (int x=left;x<left+n*step;x+=step) s.put(x,f,U'·',p.faint);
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
                s.put(x+dx,y+rows-1-j,0x2580+sub,mix(p.sub,p.trace,.3f+.7f*ratio));
        }
        int peakY=std::min(rows-1,int(peak*rows));
        if (peak>0.028f && peakY*8>=height)
            for (int dx=0;dx<barW;++dx) s.put(x+dx,y+rows-1-peakY,U'▔',p.peak);
        if (x-last>=9 && x+5<s.w) {
            auto label=frequency(Analyzer::edge(i,n));
            s.text(x,y+rows,label,p.dim);
            last=x;
        }
    }
    s.text(2,y+rows,"Hz",p.sub);
}

void history(Screen& s,const Analyzer& a,int y,int h,const Palette& p) {
    std::array<int,24> ramp{};
    for (int i=0;i<24;++i) {
        float t=i/23.f;
        ramp[i]=t<.35f ? mix(p.bg,p.sub,t/.35f) : mix(p.sub,p.peak,(t-.35f)/.65f);
    }
    auto heat=[&](float v) { return ramp[std::clamp(int(v*26),0,23)]; };
    int w=s.w-9;
    for (int row=0;row<h;++row) {
        auto index=[&](int half){return (2*h-2*row-half)*Analyzer::historyBands/(2*h);};
        if (!(row%3) || row==h-1) {
            int band=index(row==h-1?2:0);
            s.right(6,y+row,frequency(Analyzer::edge(band,Analyzer::historyBands)),p.dim);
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
void meters(Screen& s,const Analyzer& a,int y,const Palette& p) {
    int n=s.w-15;
    auto db=[](float v){return 20*std::log10(std::max(v,0.00001f));};
    for (int c=0;c<2;++c) {
        s.put(1,y+c,c?'R':'L',p.dim);
        float val=db(a.level(c)), peak=db(a.maximum(c));
        int pos=std::clamp(int((peak+48)*n/48),0,n-1);
        for (int j=0;j<n;++j) {
            float t=(j+0.5f)/n;
            int color=t<.90f?p.trace:p.warning;
            s.put(3+j,y+c,t<1.f+val/48.f?U'▌':U'·',t<1.f+val/48.f?color:p.faint);
        }
        if (peak>-48) s.put(3+pos,y+c,U'▌',p.peak);
        s.right(s.w-1,y+c,dbLabel(a.level(c)),p.dim);
    }
}
void player(Screen& s,const State& v,const Analyzer& a,const Palette& p) {
    int top=v.fullscreen?0:3, height=s.h-2*top;
    int pad=s.w>=80?3:1;
    if (!v.fullscreen) {
        nowPlaying(s,v,p,pad);
        controls(s,v,p,pad);
        if (v.mode>=3 && height>=13) {
            meters(s,a,top+height-2,p);
            height-=3;
        }
    }
    switch (v.mode) {
        case 0: ridge(s,a,top,height,p); break;
        case 1: deck(s,a,top,height,p); break;
        case 2: vectorScope(s,a,top,height,p); break;
        case 3: spectrum(s,a,top,height,p); break;
        case 4: oscilloscope(s,a,top,height,p); break;
        case 5: history(s,a,top,height,p); break;
        case 6: {
            int rows=2*((height+1)/5);
            oscilloscope(s,a,top,rows,p);
            spectrum(s,a,top+rows,height-rows,p);
            break;
        }
    }
    std::string status=v.notice;
    if (status.empty() && !v.player.error.empty()) status=v.player.error;
    if (status.empty() && v.stopped) status="Queue finished. Press Space to restart.";
    if (!status.empty()) {
        int row=v.fullscreen?s.h-1:s.h-3;
        s.fill(0,row,s.w,p.bg);
        s.text(pad,row,status,p.warning,p.bg,s.w-2*pad);
    }
}

void list(Screen& s,const State& v,const Palette& p) {
    const bool files=v.panel==Panel::Files, drives=v.panel==Panel::Drives;
    const int n=drives?int(v.drives.size()):files?int(v.files.size()):int(v.queue.size());
    const int cur=drives?v.driveCursor:files?v.cursor:v.selected;
    s.text(2,1,drives?"DRIVES":files?"FILES":"QUEUE",p.accent);
    std::string count=n?std::to_string(cur+1)+" / "+std::to_string(n):"0 / 0";
    s.right(s.w-2,1,count,p.dim);
    const auto heading=drives?"Select a volume":files?utf(v.folder):"Playback order";
    s.text(10,1,heading,p.text,p.bg,s.w-int(count.size())-14);
    s.fill(2,2,s.w-4,p.bg,U'─',p.faint);
    int rows=s.h-6;
    int first=std::clamp(cur-rows/2,0,std::max(0,n-rows));
    if (!n) s.text(2,4,drives?"No drives found. Press R to refresh.":"No music here. Press D for the demo.",p.dim);
    for (int row=0;row<rows && first+row<n;++row) {
        int i=first+row,y=row+3;
        const bool sel=i==cur;
        const int bg=sel?p.faint:p.bg;
        s.fill(1,y,s.w-2,bg);
        if (sel) s.put(1,y,U'▌',p.accent,bg);
        if (drives) {
            const auto& drive=v.drives[i];
            const int split=std::max(25,s.w*2/5);
            s.right(6,y,two(i+1),sel?p.text:p.sub,bg);
            s.text(8,y,drive.label,p.accent,bg,split-10);
            s.text(split,y,utf(drive.root),sel?p.text:p.dim,bg,s.w-split-2);
            continue;
        }
        const auto& path=files?v.files[i].file:v.queue[i];
        const auto kind=files?v.files[i].kind:EntryKind::Track;
        const bool dir=kind!=EntryKind::Track;
        const bool active=!dir && v.hasTrack() && v.queue[v.index]==path && (files || i==v.index);
        if (active) s.put(3,y,U'►',p.accent,bg);
        else s.right(6,y,two(i+1),sel?p.text:p.sub,bg);
        const auto label=kind==EntryKind::Drives?"..  Drives":kind==EntryKind::Parent?"../":name(path)+(dir?"/":"");
        s.text(8,y,label,active||dir?p.accent:p.text,bg,s.w-(files?28:18));
        s.right(s.w-(files?12:2),y,kind==EntryKind::Drives?"<LIST>":dir?"<DIR>":format(path),dir?p.accent:p.dim,bg);
        if (files && !dir) s.right(s.w-2,y,real(v.files[i].bytes/1048576.)+" M",sel?p.text:p.dim,bg);
    }
    auto now=v.hasTrack()?"Now    "+name(v.queue[v.index]):"Ready  /  Audio files and tracker modules";
    s.text(2,s.h-3,v.notice.empty()?now:v.notice,v.notice.empty()?p.dim:p.warning,p.bg,s.w-4);
}

void help(Screen& s,const Palette& p) {
    const char* rows[][2]={
        {"Space","Pause, resume or replay"},
        {"Left / Right","Seek 5 seconds"},
        {"Up / Down  + / -","Volume in 5% steps"},
        {"N / P   Home","Next, previous, restart"},
        {"M    R","Mute, repeat off / all / one"},
        {"1  2  3","Ridge, deck, vector"},
        {"4  5  6  7","Spectrum, scope, history, split"},
        {"V    C","Next view, cycle palette"},
        {"F    Esc","Fullscreen, back"},
        {"O    L    Tab","Files, drives, queue"},
        {"Enter   Backspace","Play or open, parent folder"},
        {"PgUp / PgDn","Page through files or queue"},
        {"D    T","Demo, reconnect audio"},
    };
    int y=s.h>=21?3:2;
    if (s.h>=21) s.fill(2,2,s.w-4,p.bg,U'─',p.faint);
    for (auto& row:rows) {
        s.text(2,y,row[0],p.accent);
        s.text(20,y++,row[1],p.text,p.bg,s.w-21);
    }
    if (s.h>=21) s.text(2,y+1,"48 kHz stereo   ·   Hann window   ·   4096 FFT",p.dim);
}

void footer(Screen& s,const State& v,const Palette& p) {
    int x=2,y=s.h-1;
    auto key=[&](std::string_view k,std::string_view label) {
        if (x+int(k.size()+label.size())+2>s.w) return;
        x=s.text(x,y,k,p.accent)+1;
        x=s.text(x,y,label,p.dim)+2;
    };
    switch (v.panel) {
        case Panel::Files:
            key("Enter","Open"); key("L","Drives"); key("BS","Parent"); key("Esc","Back"); key("D","Demo"); break;
        case Panel::Drives: key("Enter","Open"); key("R","Refresh"); key("Esc","Back"); break;
        case Panel::Queue: key("Enter","Play");key("Tab","Back");key("O","Files");key("L","Drives");break;
        case Panel::Help: key("Esc","Back");break;
        case Panel::Player: break;
    }
    if (v.panel!=Panel::Help) key("?","Help");
    key("Q","Quit");
}
}

void paint(Screen& s,const State& v,const Analyzer& a) {
    const auto& p=palette(v.theme,v.mode);
    s.clear(p.bg);
    if (s.w<52 || s.h<17) {
        s.text(0,0,"gushchizm  /  Resize to 52 x 17",p.accent);
        s.text(0,1,"Q  Quit",p.text);
        return;
    }
    if (v.panel==Panel::Player && v.hasTrack()) {
        player(s,v,a,p);
        return;
    }
    wordmark(s,2,0,p);
    s.right(s.w-2,0,v.panel==Panel::Help?"KEYBOARD":v.noDevice?"NO DEVICE  T Retry":
            v.silent?"SILENT MODE":GUSHCHIZM_SERIES,p.dim);
    if (v.panel==Panel::Help) help(s,p);
    else list(s,v,p);
    footer(s,v,p);
}
}
