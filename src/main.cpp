#include "terminal.hpp"
#include "ui.hpp"
#include <algorithm>
#include <array>
#include <cctype>
#include <chrono>
#include <cstdlib>
#include <iostream>
#include <stdexcept>
#include <thread>

namespace gushchizm {
using namespace std::chrono_literals;
namespace {
constexpr auto usage="gushchizm " GUSHCHIZM_SERIES R"(   /   Terminal music player
Usage: gushchizm [options] [file or directory ...]
  No arguments      Open the file selector in this directory
  --demo            Play Midnight Bus, the built-in synth track
  --view MODE       ridge (default), deck, vector, spectrum, scope, history, split
  --palette NAME    auto (default), amber, phosphor, ice, ivory
  --fullscreen      Fill the terminal with the visualizer
  --256             Use indexed colours on terminals without true colour
  --volume 0-100    Initial playback level (default 65)
  --ascii           Use plain ASCII for interface graphics
  --silent          Run the analyzer without opening an audio device
  --help            Print this help
  --version         Print version
  --                Treat remaining arguments as paths

MP3, WAV, FLAC, AIFF, Ogg Vorbis, Opus, AAC, M4A, ALAC, MOD, XM, S3M, IT.
Directories are read one level deep.
Space pause  Left/Right seek  Up/Down volume  N/P next/prev
1-7 view   V next view   C palette   F fullscreen   Esc back
O files   L drives   Tab queue   D demo   ? help   Q quit
)"
#ifdef __linux__
"Uses FFmpeg libraries (LGPL 2.1 or later) for AAC and Apple Lossless.\n"
#endif
;

std::vector<Entry> scan(const fs::path& path,bool folders,std::error_code& ec) {
    std::vector<Entry> result;
    for (fs::directory_iterator it(path,ec),end; !ec && it!=end; it.increment(ec)) {
        auto p=it->path();
        std::error_code err;
        if (it->is_directory(err)) {
            if (folders && !utf(p.filename()).starts_with('.')) result.push_back({p,EntryKind::Folder});
        } else if (supported(p) && it->is_regular_file(err)) {
            auto bytes=it->file_size(err);
            result.push_back({p,EntryKind::Track,err?0:bytes});
        }
    }
    std::sort(result.begin(),result.end(),[](auto& a,auto& b){
        if (a.kind!=b.kind) return a.kind==EntryKind::Folder;
        return a.file.filename().native()<b.file.filename().native();
    });
    if (folders && !ec) {
        const bool atRoot=isDriveRoot(path);
        result.insert(result.begin(),Entry{atRoot?fs::path{}:path.parent_path(),
                                          atRoot?EntryKind::Drives:EntryKind::Parent});
    }
    return result;
}

class SilentOutput final : public Output {
    std::atomic<bool> stop{false};
    std::thread clock;
public:
    explicit SilentOutput(Engine& engine) : clock([this,&engine]{
        std::array<Frame,480> out;
        auto t=Time::now();
        while (!stop.load()) {
            Engine::pull(&engine,out.data(),out.size());
            t+=10ms;
            if (t+50ms<Time::now()) t=Time::now();
            std::this_thread::sleep_until(t);
        }
    }) {}
    ~SilentOutput() override { stop.store(true); clock.join(); }
};

struct App {
    State v;
    Engine engine;
    std::unique_ptr<Output> device;
    Analyzer analyzer;
    Screen screen;
    bool running=true;
    int failures=0;
    Time::time_point skipAt{};
    void message(std::string text) {
        v.notice=std::move(text);
        v.noticeUntil=Time::now()+3s;
    }
    void showDrives(bool refresh=false) {
        auto focus=v.folder;
        if (refresh) {
            if (!v.drives.empty()) focus=v.drives[v.driveCursor].root;
        } else {
            v.beforeDrives=v.panel;
            if (v.panel!=Panel::Files && v.hasTrack() && !v.queue[v.index].empty())
                focus=v.queue[v.index];
        }
        v.drives=listDrives();
        v.driveCursor=std::max(0,containingDrive(v.drives,focus));
        v.panel=Panel::Drives;
        v.notice.clear();
        if (refresh) message("Drive list refreshed.");
    }
    void browse(fs::path location) {
        auto previous=v.folder;
        std::error_code ec;
        auto folder=fs::absolute(location,ec).lexically_normal();
        if (ec) { message("Cannot open folder: "+ec.message()); return; }
        if (folder.filename().empty() && folder.has_relative_path()) folder=folder.parent_path();
        auto entries=scan(folder,true,ec);
        if (ec) { message("Cannot read directory: "+ec.message()); return; }
        if (v.panel==Panel::Drives) v.notice.clear();
        v.files=std::move(entries);
        v.folder=folder;
        v.cursor=0;
        fs::path focus=previous;
        if (v.hasTrack() && v.queue[v.index].parent_path()==folder) focus=v.queue[v.index];
        for (int i=0;i<int(v.files.size());++i)
            if (v.files[i].file==focus) { v.cursor=i; break; }
        v.panel=Panel::Files;
    }
    void openDrive() {
        if (v.drives.empty()) return;
        auto root=v.drives[v.driveCursor].root;
        // A removed device can leave an empty mount directory behind.
        auto current=listDrives();
        if (std::none_of(current.begin(),current.end(),[&](const Drive& d){return d.root==root;})) {
            showDrives(true);
            message("Drive disconnected. Choose another drive.");
            return;
        }
        browse(root);
    }
    void parentFolder() {
        if (v.files.empty() || v.files.front().kind==EntryKind::Drives) showDrives();
        else browse(v.folder.parent_path());
    }
    void sound() {
        device.reset();
        if (!v.silent) {
            try {
                device=openOutput(Engine::pull,&engine);
                v.noDevice=false;
                return;
            } catch (const std::exception& e) {
                v.noDevice=true;
                message(std::string(e.what())+"  /  T retry");
            }
        }
        device=std::make_unique<SilentOutput>(engine);
    }
    void start(int index,Frames position=0,bool keepPause=false) {
        if (!v.hasTrack()) return;
        if (!device) sound();
        v.index=index;
        v.stopped=false;
        skipAt={};
        if (!keepPause) engine.setPaused(false);
        engine.start(v.queue[index],position);
        v.player=engine.status();
        analyzer.reset();
    }
    void step(int delta) {
        if (!v.hasTrack()) return;
        int n=int(v.queue.size());
        start((v.index+n+delta)%n);
    }
    void chooseFile() {
        if (v.files.empty()) return;
        auto& chosen=v.files[v.cursor];
        if (chosen.kind==EntryKind::Drives) { showDrives(); return; }
        if (chosen.kind!=EntryKind::Track) { browse(chosen.file); return; }
        v.queue.clear();
        int selected=0;
        for (const auto& entry:v.files) if (entry.kind==EntryKind::Track) {
            if (entry.file==chosen.file) selected=int(v.queue.size());
            v.queue.push_back(entry.file);
        }
        v.panel=Panel::Player;
        failures=0;
        start(selected);
    }
    void tick(float dt) {
        if (Time::now()>=v.noticeUntil) v.notice.clear();
        if (!v.hasTrack()) return;
        v.player=engine.status();
        engine.analyze([this](auto* samples,auto n){analyzer.feed(samples,n);});
        if (!v.player.paused) analyzer.update(dt);
        if (v.stopped) return;
        if (!v.player.error.empty()) {
            if (skipAt==Time::time_point{}) {
                skipAt=Time::now()+1100ms;
                ++failures;
                message("Cannot play "+utf(v.queue[v.index].filename())+"  /  "+v.player.error);
            }
            if (Time::now()>=skipAt) {
                if (failures>=int(v.queue.size()) ||
                    (v.index+1==int(v.queue.size()) && v.repeat!=Repeat::All)) v.stopped=true;
                else step(1);
            }
        } else if (v.player.ended) {
            failures=0;
            if (v.repeat==Repeat::One) start(v.index);
            else if (v.index+1<int(v.queue.size()) || v.repeat==Repeat::All) step(1);
            else {v.stopped=true; analyzer.reset();}
        } else if (v.player.ready && v.player.position>0) failures=0;
    }
    void button(int k) {
        if (k>='A' && k<='Z') k+='a'-'A';
        if (k==Quit || k=='q') {running=false;return;}
        if (k=='?' || k==F1 || k=='h') {
            if (v.panel==Panel::Help) v.panel=v.beforeHelp;
            else {v.beforeHelp=v.panel;v.panel=Panel::Help;}
            return;
        }
        if (v.panel==Panel::Help) {v.panel=v.beforeHelp;return;}
        if (v.panel==Panel::Drives) {
            if (k==Escape || k==Backspace || k==Left || k=='l') {
                v.panel=v.beforeDrives;
                v.notice.clear();
                return;
            }
            if (k=='r') {showDrives(true);return;}
        } else if (k=='l') {showDrives();return;}
        if (k==Escape) {
            if (v.panel!=Panel::Player && v.hasTrack()) v.panel=Panel::Player;
            else if (v.panel==Panel::Player && v.fullscreen) v.fullscreen=false;
            else if (!v.hasTrack()) running=false;
            return;
        }
        if (k=='d') {v.queue={fs::path{}};v.panel=Panel::Player;failures=0;start(0);return;}
        if (k=='t' && v.hasTrack()) {v.silent=false;sound();return;}
        if (k=='f' && v.panel==Panel::Player) {
            v.fullscreen=!v.fullscreen;
            return;
        }
        if (k=='c') {
            v.theme=static_cast<Theme>((static_cast<int>(v.theme)+1)%int(themes.size()));
            return;
        }
        if (k=='o') {
            if (v.panel==Panel::Files && v.hasTrack()) v.panel=Panel::Player;
            else browse(v.hasTrack() && !v.queue[v.index].empty() ?
                        v.queue[v.index].parent_path() : v.folder);
            return;
        }
        if (k==Tab) {
            if (!v.hasTrack()) {message("Select a file or press D for the built-in demo.");return;}
            v.panel=v.panel==Panel::Queue ? Panel::Player : Panel::Queue;
            v.selected=v.index;
            return;
        }
        if (v.panel==Panel::Queue || v.panel==Panel::Files || v.panel==Panel::Drives) {
            const bool files=v.panel==Panel::Files, drives=v.panel==Panel::Drives;
            int& cursor=drives?v.driveCursor:files?v.cursor:v.selected;
            int n=drives?int(v.drives.size()):files?int(v.files.size()):int(v.queue.size());
            if (files && (k==Backspace || k==Left)) {parentFolder();return;}
            if (k==Enter || (k==Right && (files || drives))) {
                if (drives) openDrive();
                else if (files) chooseFile();
                else {v.panel=Panel::Player;failures=0;start(cursor);}
                return;
            }
            int page=std::max(1,screen.h-10);
            if (k==Up || k=='k') --cursor;
            else if (k==Down || k=='j') ++cursor;
            else if (k==PgUp) cursor-=page;
            else if (k==PgDn) cursor+=page;
            else if (k==Home) cursor=0;
            else if (k==End) cursor=n-1;
            cursor=std::clamp(cursor,0,std::max(0,n-1));
            if (k==Up || k==Down || k==Left || k==Right || k==Home) return;
        }
        if (k=='+' || k=='=' || k==Up || k=='-' || k==Down) {
            v.volume=std::clamp(v.volume+((k==Down || k=='-')?-5:5),0,100);
            v.muted=false;engine.setVolume(v.volume);
        } else if (k=='m') {
            v.muted=!v.muted; engine.setVolume(v.muted?0:v.volume);
        } else if (k=='r') {
            v.repeat=static_cast<Repeat>((int(v.repeat)+1)%3);
        } else if (!v.hasTrack()) return;
        else if (k==' ') {
            if (v.stopped) {failures=0;start(v.player.error.empty()?0:v.index);}
            else engine.setPaused(!engine.status().paused);
        } else if (k=='n' || k=='p') {failures=0;step(k=='n'?1:-1);}
        else if (k==Left || k==Right || k==Home) {
            auto s=engine.status();
            auto len=s.info.duration;
            if (!len && v.player.position==0) return;
            Frames offset=5*Rate;
            Frames pos=k==Home ? 0 : k==Left ? (s.position>offset?s.position-offset:0) :
                       (len ? std::min(len-1,s.position+offset) : s.position+offset);
            start(v.index,pos,true);
        } else if ((k>='1' && k<'1'+int(views.size())) || k=='v') {
            v.panel=Panel::Player;
            v.mode=k=='v'?(v.mode+1)%int(views.size()):k-'1';
        }
    }
    int run() {
        Terminal term;
        if (v.hasTrack()) { v.panel=Panel::Player; start(0); }
        else browse(v.folder);
        auto last=Time::now()-33ms, due=Time::now();
        while (running) {
            for (int i=0;i<48 && running;++i) {
                int k=term.key();
                if (k==None) break;
                button(k);
            }
            if (!running) break;
            auto now=Time::now();
            tick(std::chrono::duration<float>(now-last).count());
            last=now;
            auto [w,h]=term.size();
            screen.begin(w,h);
            paint(screen,v,analyzer);
            term.write(screen.flush());
            due+=33333us;
            if (due<Time::now()) due=Time::now();
            std::this_thread::sleep_until(due);
        }
        return 0;
    }
};

int launch(const std::vector<fs::path>& args) {
    auto app=std::make_unique<App>();
    auto& v=app->v;
    v.folder=fs::current_path();
    if (const char* program=std::getenv("TERM_PROGRAM"))
        app->screen.trueColor=std::string_view(program)!="Apple_Terminal";
    bool flags=true;
    for (std::size_t i=0;i<args.size();++i) {
        const auto& p=args[i];
        auto arg=utf(p);
        if (flags && arg=="--") { flags=false; continue; }
        if (flags && arg.starts_with('-')) {
            if (arg=="--help" || arg=="-h") {std::cout<<usage;return 0;}
            else if (arg=="--version") {std::cout<<"gushchizm " GUSHCHIZM_VERSION "\n";return 0;}
            else if (arg=="--ascii") app->screen.ascii=true;
            else if (arg=="--fullscreen") v.fullscreen=true;
            else if (arg=="--256") app->screen.trueColor=false;
            else if (arg=="--silent") v.silent=true;
            else if (arg=="--demo") v.queue.emplace_back();
            else if (arg=="--volume" && i+1<args.size()) {
                auto n=utf(args[++i]);
                if (n.empty() || n.size()>3 || n.find_first_not_of("0123456789")!=std::string::npos ||
                    std::stoi(n)>100) throw std::runtime_error("Expected volume 0-100");
                v.volume=std::stoi(n);
                app->engine.setVolume(v.volume);
            } else if (arg=="--view" && i+1<args.size()) {
                auto mode=utf(args[++i]);
                auto pos=std::find(views.begin(),views.end(),mode);
                if (pos==views.end()) throw std::runtime_error("Unknown view: "+mode+" (see --help)");
                v.mode=int(pos-views.begin());
            } else if (arg=="--palette" && i+1<args.size()) {
                auto name=utf(args[++i]);
                auto pos=std::find(themes.begin(),themes.end(),name);
                if (pos==themes.end()) throw std::runtime_error("Unknown palette: "+name+" (see --help)");
                v.theme=static_cast<Theme>(pos-themes.begin());
            } else throw std::runtime_error("Invalid option: "+arg+" (see --help)");
            continue;
        }
        auto path=fs::absolute(p).lexically_normal();
        if (fs::is_directory(path)) {
            std::error_code ec;
            auto list=scan(path,false,ec);
            if (ec) throw std::runtime_error("Cannot read folder: "+arg);
            if (list.empty()) {v.folder=path;app->message("No supported audio files in this folder.");}
            for (auto& f:list) v.queue.push_back(f.file);
        } else if (fs::is_regular_file(path) && supported(path)) {
            v.queue.push_back(path);
        } else throw std::runtime_error("Missing or unsupported path: "+arg);
    }
    return app->run();
}
}
}
#ifdef _WIN32
int wmain(int argc,wchar_t** argv) {
#else
int main(int argc,char** argv) {
#endif
    try {return gushchizm::launch(std::vector<std::filesystem::path>(argv+1,argv+argc));}
    catch (const std::exception& e) {std::cerr<<"gushchizm: "<<e.what()<<"\n";return 1;}
}
