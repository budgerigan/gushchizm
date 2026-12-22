#include "analyzer.hpp"
#include "engine.hpp"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <numbers>
#include <stdexcept>
#include <thread>

namespace {
using namespace gushchizm;
namespace fs = std::filesystem;
using namespace std::chrono_literals;

void require(bool ok, const char* message) {
    if (!ok) throw std::runtime_error(message);
}

template<class Predicate>
void eventually(Predicate done, const char* message) {
    const auto limit = std::chrono::steady_clock::now() + 10s;
    while (!done()) {
        require(std::chrono::steady_clock::now() < limit, message);
        std::this_thread::sleep_for(1ms);
    }
}

bool silent(Frame f) { return f.l == 0.f && f.r == 0.f; }

void testAnalyzer() {
    auto analyzer = std::make_unique<Analyzer>();
    std::array<Frame, Analyzer::N> pcm{};
    constexpr float dt = 1.f / 30;
    auto peak = [&] {
        const auto& spectrum = analyzer->spectrum();
        return int(std::max_element(spectrum.begin(), spectrum.end()) - spectrum.begin());
    };
    analyzer->feed(pcm.data(), pcm.size());
    require(analyzer->update(dt) && analyzer->spectrum()[peak()] == 0, "Silence has energy");
    require(!analyzer->update(dt), "History advanced without new samples");

    // Force a wrap and split the Hann window across unequal callback sizes.
    analyzer->feed(pcm.data(), 17);
    for (auto [left, right] : {Frame{1,1}, Frame{1,-1}, Frame{1,0}, Frame{0,1}}) {
        for (std::size_t i = 0; i < pcm.size(); ++i) {
            float s = float(.75 * std::sin(2 * std::numbers::pi * 1000 * i / Rate));
            pcm[i] = {left*s, right*s};
        }
        analyzer->feed(pcm.data(), 197);
        analyzer->feed(pcm.data()+197, pcm.size()-197);
        require(analyzer->update(dt), "Missing analyzer update");
        const int bin = peak();
        require(std::abs(Analyzer::hz(bin) - 1000) <= Analyzer::hz(1)/2, "Wrong 1 kHz peak");
        require(analyzer->spectrum()[bin] > (left*right == 0 ? .89f : .94f), "Channel cancellation");
        require(std::abs(analyzer->level(0) - .75f*left) < .001f &&
                std::abs(analyzer->level(1) - .75f*std::abs(right)) < .001f, "Wrong channel levels");
        const auto& line = analyzer->past(0);
        require(*std::max_element(line.begin(), line.end()) > .89f, "Missing waterfall peak");
        const auto scope = analyzer->scope(96);
        require(std::abs(scope[12].l) + std::abs(scope[12].r) > .6f, "Scope lost its trigger");
        analyzer->reset();
        require(analyzer->spectrum()[peak()] == 0 && analyzer->level(0) == 0 &&
                analyzer->maximum(1) == 0 && silent(analyzer->scope(96)[12]) &&
                analyzer->past(0) == Analyzer::Slice{} && !analyzer->update(dt), "Reset left stale data");
    }
}

// 16-bit stereo with a polarity change at frame 2,048 and a partial final block.
constexpr unsigned split = 2048, length = 5183;

struct Fixtures {
    fs::path dir, wave, broken;
    Fixtures() {
        dir = fs::temp_directory_path() /
              ("gushchizm-test-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
        wave = dir / u8"Тест стерео.wav";
        broken = dir / "broken.wav";
        require(fs::create_directory(dir), "Cannot create temporary directory");
    }
    void writeFiles() const {
        std::ofstream out(wave, std::ios::binary);
        auto little = [&](unsigned value, int bytes) {
            for (int i = 0; i < bytes; ++i) out.put(char((value >> (8*i)) & 255));
        };
        out.write("RIFF",4); little(36 + length*4,4);
        out.write("WAVEfmt ",8); little(16,4); little(1,2); little(2,2);
        little(Rate,4); little(Rate*4,4); little(4,2); little(16,2);
        out.write("data",4); little(length*4,4);
        for (unsigned i = 0; i < length; ++i) {
            little(i < split ? 0x4000 : 0xC000,2);
            little(i < split ? 0xE000 : 0x2000,2);
        }
        out.close();
        require(out.good(), "Cannot write WAV");
        std::ofstream bad(broken, std::ios::binary);
        bad.write("RIFFxxxxWAVE",12);
        bad.close();
        require(bad.good(), "Cannot write invalid WAV");
    }
    ~Fixtures() {
        std::error_code ec;
        fs::remove_all(dir, ec);
    }
};

void testDecoders(const Fixtures& files) {
    auto wave = openFile(files.wave);
    require(wave->info.duration == length && wave->info.sourceRate == Rate &&
            wave->info.channels == 2, "Wrong WAV properties");
    std::array<Frame, 1024> buf{};
    wave->seek(split-1);
    require(wave->read(buf.data(), 2) == 2 && buf[0].l == .5f && buf[0].r == -.25f &&
            buf[1].l == -.5f && buf[1].r == .25f, "Wrong PCM or off-by-one seek");
    wave->seek(length-5);
    require(wave->read(buf.data(), buf.size()) == 5 && !wave->read(buf.data(), 1), "WAV EOF");
    bool rejected = false;
    try { openFile(files.broken); } catch (const std::runtime_error&) { rejected = true; }
    require(rejected, "Invalid file accepted");

    auto demo = openDemo();
    require(!demo->info.title.empty() && demo->info.duration > Rate, "Invalid demo metadata");
    demo->seek(Rate);
    require(demo->read(buf.data(),buf.size()) == buf.size(), "Short demo read");
    require(std::all_of(buf.begin(),buf.end(),[](Frame f){
        return std::abs(f.l) <= 1 && std::abs(f.r) <= 1;
    }) && !std::all_of(buf.begin(),buf.end(),silent), "Demo silent or out of range");
    demo->seek(Rate + 789);
    Frame replay;
    require(demo->read(&replay,1) && std::abs(replay.l - buf[789].l) < 1e-5f &&
            std::abs(replay.r - buf[789].r) < 1e-5f, "Demo seek is not deterministic");
    demo->seek(demo->info.duration-2);
    require(demo->read(buf.data(),3) == 2 && !demo->read(buf.data(),1), "Demo EOF");
}

void testEngine(const Fixtures& files) {
    // Drive the actual device callback manually. No device or wall-clock playback needed.
    auto e = std::make_unique<Engine>();
    std::array<Frame, 503> out;
    auto pull = [&] {
        out.fill({1,1});
        Engine::pull(e.get(),out.data(),out.size());
    };
    auto paused = [&](Frames at) {
        pull();
        auto s = e->status();
        require(s.paused && s.position == at && std::all_of(out.begin(),out.end(),silent),
                "Pause advanced or leaked sound");
    };
    e->setVolume(100);
    e->start(files.broken);
    eventually([&]{return !e->status().error.empty();}, "Missing decoder error");
    e->start({});
    eventually([&]{pull(); return e->status().position > 0;}, "Demo did not start");
    require(e->status().ready && e->status().error.empty(), "Failed to recover after invalid file");

    // Leave demo samples unread: neither the device nor analyzer should see them after a switch.
    e->setPaused(true);
    e->start(files.wave);
    e->analyze([](const Frame*,std::size_t){throw std::runtime_error("Old monitor samples");});
    eventually([&]{paused(0); return e->status().ready;}, "Switch while paused timed out");
    require(e->status().info.duration == length, "Stale track metadata");
    e->setPaused(false);
    eventually([&]{pull(); return e->status().position > 0;}, "Resume failed");
    require(out.back().l == .5f && out.back().r == -.25f, "Wrong track or volume");
    const auto at = e->status().position;
    require(at == out.size(), "Wrong playhead");
    std::size_t seen = 0;
    auto analyzer = std::make_unique<Analyzer>();
    e->analyze([&](const Frame* pcm,std::size_t n) {
        require(n + seen <= out.size(), "Too much monitor data");
        analyzer->feed(pcm,n);
        for (std::size_t i=0; i<n; ++i,++seen)
            require(pcm[i].l == out[seen].l && pcm[i].r == out[seen].r, "Monitor differs from output");
    });
    require(seen == at && analyzer->update(.03f) && analyzer->level(0) == .5f, "Missing monitor data");
    e->setPaused(true);
    paused(at);
    e->start(files.wave,split);
    eventually([&]{paused(split); return e->status().ready;}, "Seek while paused timed out");
    e->setPaused(false);
    std::size_t afterSeek = 0;
    eventually([&]{
        pull();
        e->analyze([&](const Frame* pcm,std::size_t n) {
            for (std::size_t i = 0; i < n; ++i)
                require(pcm[i].l < 0 && pcm[i].r > 0, "Pre-seek audio leaked");
            afterSeek += n;
        });
        return e->status().ended;
    }, "End marker timed out");
    require(afterSeek == length - split && e->status().position == length, "Dropped final samples");
    pull();
    require(std::all_of(out.begin(),out.end(),silent), "Output after EOF");
    e->start(files.wave);
    eventually([&]{pull(); return e->status().position > 0;}, "Replay failed");
    require(!e->status().ended && out.back().l > 0, "Replay retained stale EOF");
}
} // namespace

int main() {
    try {
        testAnalyzer();
        Fixtures files;
        files.writeFiles();
        testDecoders(files);
        testEngine(files);
        std::cout << "Analyzer, WAV, demo, playback and monitor tests passed.\n";
    } catch (const std::exception& e) {
        std::cerr << "Audio test failed: " << e.what() << '\n';
        return 1;
    }
}
