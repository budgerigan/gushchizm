#include "engine.hpp"
#include <algorithm>
#include <chrono>
#include <cstring>
#include <stdexcept>

namespace gushchizm {
using namespace std::chrono_literals;
static_assert(std::atomic<Frames>::is_always_lock_free);
Engine::Engine() : worker(&Engine::decode,this) {}
Engine::~Engine() {
    stopping.store(true);
    worker.join();
}
void Engine::setVolume(int percent) { volume.store(std::clamp(percent,0,100)); }

void Engine::start(const std::filesystem::path& path, Frames position) {
    std::lock_guard lock(guard);
    file = path;
    from = position;
    info = {};
    error.clear();
    ready = false;
    requested.fetch_add(1);
}
Engine::Status Engine::status() {
    std::lock_guard lock(guard);
    auto gen = requested.load();
    return {info, error, playing.load()==gen ? played.load() : from,
            ready, gen!=0 && finished.load()==gen, paused.load()};
}
void Engine::decode() {
    std::uint64_t current=0;
    std::filesystem::path opened;
    std::unique_ptr<Decoder> decoder;
    Frames next=0;
    bool active=false;
    while (!stopping.load()) {
        try {
            if (requested.load()!=current) {
                std::filesystem::path path;
                {
                    std::lock_guard lock(guard);
                    current=requested.load();
                    path=file;
                    next=from;
                }
                if (!decoder || opened!=path) {
                    decoder = path.empty() ? openDemo() : openFile(path);
                    opened=path;
                    if (next) decoder->seek(next);
                } else {
                    decoder->seek(next);
                }
                active=true;
                std::lock_guard lock(guard);
                if (requested.load()!=current) continue;
                info=decoder->info;
                ready=true;
            }
            auto b = active ? audio.reserve() : nullptr;
            if (!b) {
                std::this_thread::sleep_for(active ? 2ms : 6ms);
                continue;
            }
            b->generation=current;
            b->start=next;
            b->count=decoder->read(b->pcm, std::size(b->pcm));
            if (!b->count && !next) throw std::runtime_error("Empty audio stream");
            next+=b->count;
            if (!b->count) active=false; // ordered end marker, consumed after the final samples
            audio.commit();
        } catch (const std::exception& e) {
            active=false;
            decoder.reset();
            std::lock_guard lock(guard);
            if (requested.load()==current) error=e.what();
        }
    }
}

void Engine::render(Frame* dst, std::size_t count) noexcept {
    const auto gen=requested.load();
    const float target=volume.load(std::memory_order_relaxed)*0.01f;
    const bool hold=paused.load();
    std::size_t used=0;
    while (used<count) {
        Block* b=audio.front();
        if (!b) break;
        // Never pop a newer generation if a seek arrived midway through this callback.
        if (b->generation>gen) break;
        if (b->generation!=gen) {
            offset=0;
            gain=0;
            audio.pop();
            continue;
        }
        if (hold) break;
        if (!b->count) {
            audio.pop();
            finished.store(gen);
            break;
        }
        auto n=std::min(count-used,b->count-offset);
        for (std::size_t i=0;i<n;++i) {
            gain+=std::clamp(target-gain,-0.0025f,0.0025f);
            Frame s=b->pcm[offset+i];
            dst[used+i]={std::clamp(s.l*gain,-1.f,1.f),std::clamp(s.r*gain,-1.f,1.f)};
        }
        // A delayed terminal can drop monitor blocks, never stall playback.
        if (auto meter=monitor.reserve()) {
            meter->generation=gen;
            meter->count=n;
            std::memcpy(meter->pcm,dst+used,n*sizeof(Frame));
            monitor.commit();
        }
        used+=n;
        offset+=n;
        played.store(b->start+offset);
        playing.store(gen);
        if (offset==b->count) { offset=0; audio.pop(); }
    }
    std::fill(dst+used,dst+count,Frame{});
}
}
