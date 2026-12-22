#include "platform.hpp"

#include <algorithm>
#include <cmath>
#include <vector>

namespace gushchizm {
namespace {
// Midnight Bus, 125 BPM. One tracker row is a sixteenth note.
constexpr Frames row = 60 * Rate / (125 * 4);
constexpr int bars = 40;

enum class Voice { kick, snare, hat, ride, bass, pad, bell, lead };

struct Note {
    Frames start, end;
    Voice voice;
    float hz, left, right;
};

// Store only the score. All oscillators and envelopes are functions of
// sample position, so a seek needs neither a preroll nor a cached mix.
struct Score {
    std::vector<Note> notes;
    Frames longest = 0;

    void add(Voice voice, float at, float rows, int key, float gain, float pan = 0) {
        const auto start = Frames(at * row);
        const auto length = Frames(rows * row);
        const float hz = 440.f * std::exp2(float(key - 69) / 12.f);
        notes.push_back({start, start + length, voice, hz, gain * (1 - pan), gain * (1 + pan)});
        longest = std::max(longest, length);
    }

    void drums(int bar) {
        if (bar == 39) return;
        const bool quiet = bar < 3 || (bar >= 20 && bar < 24) || bar == 38;
        const bool fill = (bar % 8 == 3);
        for (int i = 0; i < 16; ++i) {
            const float s = float(bar * 16 + i);
            if (i == 0 || (!quiet && i % 4 == 0 && !(fill && i == 12)) ||
                (!quiet && bar % 2 && i == 10) || (quiet && bar > 0 && i == 7))
                add(Voice::kick, s, 2.8f, 0, i == 10 ? .30f : .45f);
            if (!quiet && (i == 4 || i == 12 || (fill && i >= 14))) {
                add(Voice::snare, s + .025f, 1.8f, 0, i < 14 ? .27f : .17f);
                add(Voice::snare, s + .17f, 1.2f, 0, .068f, -.34f);
            }
            if (bar == 0 || (bar == 27 && i >= 12)) continue;
            if (i % 4 == 2 && (!quiet || bar == 2))
                add(Voice::ride, s, 1.6f, 0, .084f, .32f);
            else if ((!quiet && (i % 2 == 0 || i % 8 == 7)) || (quiet && i % 4 == 2))
                add(Voice::hat, s + (i % 2 ? .07f : 0.f), .67f, 0,
                    i % 2 ? .046f : .069f, -.28f);
        }
    }

    void melody(int bar) {
        // Each phrase is written as row, duration and MIDI pitch.
        struct Hit { int at, length, pitch; };
        static constexpr Hit hook[8][7] = {
            {{0,3,73}, {3,1,76}, {4,4,78}, {10,2,76}, {12,2,73}, {15,1,71}},
            {{0,5,69}, {7,1,68}, {8,3,69}, {11,2,73}, {14,2,76}},
            {{0,3,73}, {3,2,71}, {6,3,69}, {10,2,64}, {12,4,68}},
            {{0,6,71}, {7,1,73}, {8,3,71}, {13,1,68}, {14,2,69}},
            {{0,3,73}, {3,1,76}, {4,4,78}, {9,1,80}, {10,4,81}, {14,2,80}},
            {{0,5,78}, {6,2,76}, {8,2,73}, {11,2,69}, {14,2,71}},
            {{0,4,73}, {5,2,69}, {7,2,71}, {10,3,73}, {14,2,76}},
            {{0,3,77}, {3,3,73}, {7,1,71}, {8,4,68}, {13,1,69}, {14,2,71}}
        };
        if (bar < 4 || bar >= 36 || (bar >= 20 && bar < 24)) return;
        const int phrase = (bar - 4) % 8;
        const bool response = bar >= 12 && bar < 20;
        for (const Hit& h : hook[phrase]) {
            if (!h.length || (response && h.length == 1)) continue;
            const int key = h.pitch - (response ? 12 : 0);
            const float s = float(bar * 16 + h.at);
            const float len = float(h.length) - .07f;
            add(Voice::lead, s, len, key, .136f, -.07f);
            add(Voice::lead, s + 3, len, key, .045f, .82f);
            add(Voice::lead, s + 6, len, key, .021f, -.85f);
            if (bar >= 28 && h.length >= 3)
                add(Voice::bell, s, len, key + 12, .057f, .36f);
        }
    }

    Score() {
        // F#m9, Dmaj7, Amaj9, Eadd9, Bm7 and C#7.
        static constexpr int chords[][5] = {
            {30, 57, 61, 64, 68}, {38, 57, 61, 66, 69}, {33, 56, 59, 61, 64},
            {28, 54, 59, 64, 68}, {35, 57, 59, 62, 66}, {37, 56, 59, 61, 65}
        };
        static constexpr int mainPart[] = {0, 1, 2, 3, 0, 1, 2, 5};
        static constexpr int bridge[]   = {4, 1, 0, 3, 0, 1, 2, 5};
        static constexpr int outro[]    = {1, 3, 0, 0};
        static constexpr int arp[]      = {1, 3, 4, 2, 3, 2, 4, 3};
        for (int bar = 0; bar < bars; ++bar) {
            const float start = float(bar * 16);
            const int idx = bar < 4 ? bar : bar < 20 ? mainPart[(bar - 4) % 8] :
                            bar < 28 ? bridge[bar - 20] : bar < 36 ? mainPart[bar - 28] :
                            outro[bar - 36];
            const auto& c = chords[idx];
            const bool sparse = bar < 2 || (bar >= 20 && bar < 24) || bar >= 38;
            drums(bar);
            melody(bar);
            for (int k = 1; k <= 4; ++k)
                add(Voice::pad, start, 17.5f, c[k], sparse ? .057f : .039f,
                    k % 2 == 0 ? -.68f : .68f);
            if (bar == 39) {
                add(Voice::bell, start, 11, 78, .135f);
                add(Voice::bass, start, 13, 30, .24f);
                break;
            }
            for (int i = 0; i < 8; ++i) {
                if (sparse && i % 2 == 1) continue;
                const int key = c[arp[i]] + 12;
                const float pan = i % 2 == 0 ? -.73f : .73f;
                const float level = sparse ? .113f : .073f;
                add(Voice::bell, start + float(i * 2), 2.25f, key, level, pan);
                add(Voice::bell, start + float(i * 2) + 3, 2.25f, key, level * .31f, -pan);
            }
            if (sparse) {
                add(Voice::bass, start, 10, c[0], .22f);
            } else {
                static constexpr int rhythm[] = {0, 3, 6, 8, 10, 11, 14};
                for (int i : rhythm) {
                    const int semitones = i == 3 || i == 11 ? 12 : i == 14 && bar % 2 ? 7 : 0;
                    add(Voice::bass, start + float(i), i == 10 ? .96f : 1.85f,
                        c[0] + semitones, i % 4 ? .224f : .182f);
                }
            }
        }
        std::stable_sort(notes.begin(), notes.end(),
            [](const Note& a, const Note& b) { return a.start < b.start; });
    }
};

float sine(float phase) {
    return std::sin(6.28318530718f * phase);
}

// Stateless noise keeps cymbals and snare tails reproducible after seeking.
float noise(std::uint32_t x) {
    x ^= x >> 16;
    x *= 0x7feb352du;
    x ^= x >> 15;
    x *= 0x846ca68bu;
    x ^= x >> 16;
    return float(x >> 8) * (1.f / 8388608.f) - 1.f;
}

float synth(const Note& n, Frames sample) {
    const float t = float(sample - n.start) / Rate;
    const float tail = float(n.end - sample) / Rate;
    const float p = t * n.hz;
    const auto seed = std::uint32_t(sample + 7 * n.start);
    const auto gate = [&](float attack, float release) {
        return std::min({1.f, t / attack, tail / release});
    };
    switch (n.voice) {
    case Voice::kick:
        return gate(.0005f, .025f) * (std::exp(-10.f*t) * sine(48*t + 2.8f*(1-std::exp(-54*t)))
               + .23f * std::exp(-690*t) * noise(seed));
    case Voice::snare:
        return gate(.001f, .018f) * (.59f*sine(177*t + .4f*(1-std::exp(-65*t))) * std::exp(-29*t)
               + noise(seed) * std::exp(-16*t));
    case Voice::hat:
    case Voice::ride: {
        const float high = .5f * (noise(seed) - noise(seed - 1));
        return gate(.0007f, .013f) * std::exp((n.voice == Voice::hat ? -62 : -17)*t)
               * (high + .14f * sine(6331*t) + .11f * sine(8593*t));
    }
    case Voice::bass:
        return gate(.004f, .032f) * (.81f*sine(p) + .22f*sine(2*p)
               + std::exp(-15*t) * (.28f*sine(3*p) + .12f*sine(5*p)));
    case Voice::pad:
        return gate(.23f, .32f) * (.5f*sine(p*.998f) + .5f*sine(p*1.002f) + .19f*sine(2*p));
    case Voice::bell:
        return gate(.003f, .07f) * std::exp(-8*t) * sine(p + .29f*std::exp(-13*t)*sine(2.01f*p));
    case Voice::lead: {
        const float x = p + .041f * sine(5.3f*t) * std::min(1.f, t*5);
        return gate(.006f, .043f) * (.75f*sine(x) + .18f*sine(x*1.006f)
               + .29f*sine(3*x) + .15f*sine(5*x) + .09f*sine(7*x));
    }
    }
    return 0;
}

struct Demo final : Decoder {
    Score score;
    Frames pos = 0;

    Demo() {
        info.title = "Midnight Bus";
        info.artist = "gushchizm Sound System";
        info.duration = row * 16 * bars;
    }

    void seek(Frames position) override { pos = std::min(info.duration, position); }

    std::size_t read(Frame* dst, std::size_t count) override {
        const Frames end = pos + std::min<Frames>(count, info.duration - pos);
        if (end == pos) return 0;
        std::fill_n(dst, end - pos, Frame{});
        const Frames from = pos > score.longest ? pos - score.longest : 0;
        auto it = std::lower_bound(score.notes.begin(), score.notes.end(), from,
            [](const Note& n, Frames frame) { return n.start < frame; });
        for (; it != score.notes.end() && it->start < end; ++it) {
            const Note& n = *it;
            for (Frames i = std::max(pos, n.start); i < std::min(end, n.end); ++i) {
                const float s = synth(n, i);
                dst[i - pos].l += s * n.left;
                dst[i - pos].r += s * n.right;
            }
        }
        for (Frames i = pos; i < end; ++i) {
            const float fade = std::min(1.f, float(info.duration - i) / Rate);
            auto& out = dst[i - pos];
            out.l = .94f * std::tanh(1.34f * out.l) * fade;
            out.r = .94f * std::tanh(1.34f * out.r) * fade;
        }
        const auto written = std::size_t(end - pos);
        pos = end;
        return written;
    }
};
} // namespace

std::unique_ptr<Decoder> openDemo() { return std::make_unique<Demo>(); }
} // namespace gushchizm
