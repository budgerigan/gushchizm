#pragma once
#include "platform.hpp"
#include <array>
#include <atomic>
#include <mutex>
#include <thread>

namespace gushchizm {
std::unique_ptr<Decoder> openDemo();

template<class T, unsigned N>
class Spsc {
    std::array<T, N> data{};
    alignas(64) std::atomic<unsigned> head{0};
    alignas(64) std::atomic<unsigned> tail{0};
public:
    // Only the producer calls reserve/commit. Only the consumer calls front/pop.
    T* reserve() {
        auto i = head.load(std::memory_order_relaxed);
        if ((i+1)%N == tail.load(std::memory_order_acquire)) return nullptr;
        return &data[i];
    }
    void commit() { head.store((head.load(std::memory_order_relaxed)+1)%N, std::memory_order_release); }
    T* front() {
        auto i = tail.load(std::memory_order_relaxed);
        return i == head.load(std::memory_order_acquire) ? nullptr : &data[i];
    }
    void pop() { tail.store((tail.load(std::memory_order_relaxed)+1)%N, std::memory_order_release); }
};

class Engine {
    struct Block {
        std::uint64_t generation;
        Frames start;
        std::size_t count;
        Frame pcm[1024];
    };
    Spsc<Block, 20> audio;
    Spsc<Block, 24> monitor;
    std::size_t offset = 0; // used by the output thread only
    float gain = 0.0f;
    std::atomic<int> volume{65};
    std::atomic<bool> paused{false}, stopping{false};
    std::atomic<std::uint64_t> requested{0}, finished{0}, playing{0};
    std::atomic<Frames> played{0};
    std::mutex guard;
    std::filesystem::path file;
    Frames from = 0;
    Info info;
    std::string error;
    bool ready = false;
    std::thread worker;
    void decode();
    void render(Frame*, std::size_t) noexcept;
public:
    Engine();
    ~Engine();
    Engine(const Engine&)=delete;
    Engine& operator=(const Engine&)=delete;
    // Empty path selects the built-in synth.
    void start(const std::filesystem::path&, Frames position = 0);
    void setPaused(bool value) { paused.store(value); }
    void setVolume(int percent);
    struct Status {
        Info info;
        std::string error;
        Frames position;
        bool ready, ended, paused;
    };
    Status status();
    static void pull(void* p, Frame* out, std::size_t n) noexcept {
        static_cast<Engine*>(p)->render(out,n);
    }
    template<class F> void analyze(F&& consume) {
        while (auto b=monitor.front()) {
            if (b->generation==requested.load()) consume(b->pcm,b->count);
            monitor.pop();
        }
    }
};
}
