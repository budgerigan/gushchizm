#include "formats.hpp"
#include "platform.hpp"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <iostream>
#include <stdexcept>

using namespace gushchizm;
namespace {
void require(bool ok, const char* message) {
    if (!ok) throw std::runtime_error(message);
}

struct Sample {
    const char* file;
    const char* extension;
    Codec decoder;
    unsigned sampleRate;
    unsigned channels;
};

constexpr Sample cases[] = {
    {"tone.ogg", ".OGG", Codec::Ogg, 44100, 1},
    {"tone.ogg", ".oga", Codec::Ogg, 44100, 1},
    {"tone.opus", ".OpUs", Codec::Ogg, 48000, 2},
    {"tone.opus", ".ogg", Codec::Ogg, 48000, 2},
    {"tone.aiff", ".AIFF", Codec::Builtin, 16000, 1},
    {"tone.aiff", ".aif", Codec::Builtin, 16000, 1},
    {"tone.mod", ".MOD", Codec::Tracker, Rate, 2},
    {"tone.xm", ".Xm", Codec::Tracker, Rate, 2},
    {"tone.s3m", ".s3m", Codec::Tracker, Rate, 2},
    {"tone.it", ".it", Codec::Tracker, Rate, 2},
    {"tone.aac", ".aac", Codec::Media, 44100, 2},
    {"tone.m4a", ".M4A", Codec::Media, 44100, 1},
    {"lossless.m4a", ".m4a", Codec::Media, 44100, 2},
    {"lossless.m4a", ".alac", Codec::Media, 44100, 2},
};

void check(const fs::path& path, const Sample& sample) {
    require(supported(path) && codec(path) == sample.decoder, "Wrong extension mapping");
    auto decoder = openFile(path);
    auto& info = decoder->info;
    std::cout << " " << info.sourceRate << " Hz / " << info.channels << " ch / "
              << info.duration << " frames" << std::flush;
    require(info.sourceRate == sample.sampleRate && info.channels == sample.channels, "Wrong source format");
    const bool module = sample.decoder == Codec::Tracker;
    const Frames expected = module ? 368640 : 57600;
    const Frames tolerance = sample.decoder == Codec::Media ? 6000 : 16;
    auto near = [&](Frames n) { return n >= expected - tolerance && n <= expected + tolerance; };
    if (sample.decoder == Codec::Ogg)
        require(info.title == "Test tone" && info.artist == "gushchizm", "Missing Ogg tags");
    if (module) require(info.title == "gushchizm test", "Missing module title");
    require(near(info.duration) || (info.duration == 0 && path.extension() == ".aac"), "Wrong duration");

    // Odd requests cross packet, tracker tick and resampler boundaries.
    std::array<Frame, 997> buffer;
    auto drain = [&] {
        Frames total = 0;
        float left = 0, right = 0;
        for (;;) {
            auto n = decoder->read(buffer.data(), buffer.size());
            if (!n) break;
            total += n;
            require(n <= buffer.size() && total <= 2 * expected, "Did not stop at EOF");
            for (std::size_t i = 0; i < n; ++i) {
                auto [l, r] = buffer[i];
                require(std::isfinite(l) && std::isfinite(r), "Nonfinite PCM");
                left = std::max(left, std::abs(l));
                right = std::max(right, std::abs(r));
            }
        }
        require(left > 0.01f && right > 0.01f && left < 1.f && right < 1.f, "Silent or clipped output");
        require(!decoder->read(buffer.data(), 1), "EOF did not persist");
        return total;
    };
    require(near(drain()), "Unexpected length");
    const Frames at = expected / 2 + 57;
    decoder->seek(at);
    require(near(drain() + at), "Wrong seek position");
    decoder->seek(0);
    require(near(drain()), "Cannot rewind");
}
} // namespace

int main(int argc, char** argv) {
    if (argc != 3) return 2;
    const bool media = std::string(argv[2]) == "media";
    const auto temp = fs::temp_directory_path() / ("gushchizm-test-" + std::string(argv[2]) +
        std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    fs::create_directory(temp);
    int failed = 0;
    for (const auto& test : cases) {
        if ((test.decoder == Codec::Media) != media) continue;
        std::cout << test.file << " as " << test.extension << std::flush;
        try {
            auto path = temp / u8"Тест 01";
            path += test.file;
            path += test.extension;
            fs::copy_file(fs::path(argv[1]) / test.file, path);
            check(path, test);
            std::cout << " OK\n";
        } catch (const std::exception& e) {
            std::cout << " FAILED: " << e.what() << '\n';
            ++failed;
        }
    }
    fs::remove_all(temp);
    return failed ? 1 : 0;
}
