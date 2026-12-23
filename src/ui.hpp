#pragma once
#include "analyzer.hpp"
#include "engine.hpp"
#include "visualizers.hpp"
#include <chrono>
#include "drives.hpp"
#include <vector>

namespace gushchizm {
using Time=std::chrono::steady_clock;
enum class EntryKind { Track, Folder, Parent, Drives };
struct Entry {
    fs::path file;
    EntryKind kind=EntryKind::Track;
    std::uintmax_t bytes=0;
};
enum class Panel { Player, Files, Drives, Queue, Help };
enum class Repeat { Off, All, One };
struct State {
    std::vector<fs::path> queue;
    std::vector<Entry> files;
    fs::path folder;
    std::vector<Drive> drives;
    int driveCursor=0;
    Panel beforeDrives=Panel::Files;
    int index=0, cursor=0, selected=0;
    int mode=0, volume=65;
    Theme theme=Theme::Auto;
    bool fullscreen=false;
    bool muted=false, silent=false, noDevice=false, stopped=false;
    Panel panel=Panel::Files, beforeHelp=Panel::Files;
    Repeat repeat=Repeat::Off;
    Engine::Status player{};
    std::string notice;
    Time::time_point noticeUntil{};
    bool hasTrack() const { return !queue.empty(); }
};
void paint(Screen& s,const State& v,const Analyzer& a);
}
