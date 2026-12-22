#include "ui.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <iostream>
#include <memory>
#include <numbers>
#include <stdexcept>
#include <utility>

namespace {
using namespace gushchizm;

void require(bool ok, const char* message) {
    if (!ok) throw std::runtime_error(message);
}

bool hasTitle(const Screen& screen) {
    std::u32string text;
    for (auto& cell : screen.cells()) text += cell.glyph;
    return text.find(U"TestTrack") != std::u32string::npos;
}

void testViews() {
    auto signal = std::make_unique<Analyzer>();
    auto silence = std::make_unique<Analyzer>();
    std::array<Frame, Rate / 30> pcm{}, quiet{};
    for (std::size_t i = 0; i < pcm.size(); ++i) {
        double t = 2 * std::numbers::pi * i / Rate;
        pcm[i] = {float(.8 * std::sin(300*t)), float(.6 * std::sin(660*t))};
    }
    // Keep both clocks in phase. A moving grid alone must not count as a signal.
    for (int i = 0; i < 96; ++i) {
        signal->feed(pcm.data(), pcm.size());
        silence->feed(quiet.data(), quiet.size());
        signal->update(1.f/30);
        silence->update(1.f/30);
    }
    require(signal->ticks() == 96 && silence->ticks() == 96, "Missing analyzer tick");

    State v;
    v.panel = Panel::Player;
    v.queue.emplace_back();
    v.player.ready = true;
    v.player.info.title = "TestTrack";
    v.player.info.duration = Rate * 60;
    Screen screen;
    auto draw = [&](const Analyzer& a, int w = 96, int h = 28) {
        screen.begin(w, h);
        paint(screen, v, a);
    };
    for (v.mode = 0; v.mode < int(views.size()); ++v.mode) {
        v.theme = Theme::Auto;
        v.fullscreen = true;
        screen.ascii = false;
        draw(*silence);
        auto idle = screen.cells();
        draw(*signal);
        require(screen.cells() != idle, "View did not react to audio");
        require(!hasTitle(screen), "Track title leaked into fullscreen");
        screen.flush();
        draw(*signal);
        require(screen.flush().empty(), "Unchanged audio caused a redraw");

        v.fullscreen = false;
        draw(*signal);
        require(hasTitle(screen), "Missing track title after leaving fullscreen");
        for (auto theme : {Theme::Amber, Theme::Phosphor, Theme::Ice, Theme::Ivory}) {
            v.theme = theme;
            draw(*signal);
            int bg = palette(theme, v.mode).bg;
            require(std::any_of(screen.cells().begin(), screen.cells().end(),
                                [bg](Cell cell) { return cell.bg == bg; }), "Palette not applied");
            require(!screen.flush().empty(), "Palette switch produced no output");
        }
        screen.ascii = true;
        for (bool full : {false, true}) {
            v.fullscreen = full;
            draw(*signal, 52, 17);
            auto output = screen.flush();
            require(!output.empty() && std::all_of(output.begin(), output.end(),
                    [](unsigned char ch) { return ch < 128; }), "Invalid ASCII rendering");
        }
    }
    for (auto size : {std::pair{52, 80}, std::pair{420, 160}}) {
        screen.ascii = false;
        for (v.mode = 0; v.mode < int(views.size()); ++v.mode) {
            draw(*signal, size.first, size.second);
            require(!screen.flush().empty(), "Empty large or portrait view");
        }
    }

    auto peak = [&] {
        float max = 0;
        for (int i = 0; i < 28; ++i) max = std::max(max, signal->band(i, 28, true));
        return max;
    };
    float held = peak();
    auto sample = signal->trace()[12];
    auto advance = [&] {
        signal->feed(quiet.data(), quiet.size());
        signal->update(1.f/30);
    };
    advance();
    require(signal->trace(1)[12].l == sample.l && signal->trace(1)[12].r == sample.r,
            "Previous sweep lost");
    require(peak() >= held, "Peak marker fell immediately");
    for (int i = 0; i < 18; ++i) advance();
    require(peak() > 0 && peak() < held, "Peak marker did not decay smoothly");
    for (int i = 0; i < 45; ++i) advance();
    require(peak() == 0, "Peak marker did not clear on silence");
    signal->reset();
    require(signal->ticks() == 0, "Reset kept the previous track's clock");
}
}

int main() {
    try {
        testViews();
        std::cout << "Visualizer and palette tests passed.\n";
    } catch (const std::exception& e) {
        std::cerr << "Visualizer test failed: " << e.what() << '\n';
        return 1;
    }
}
