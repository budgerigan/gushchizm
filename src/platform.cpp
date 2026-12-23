#include "platform.hpp"
#include "tags.hpp"
#include "formats.hpp"
#include "miniaudio.h"

#include <algorithm>
#include <cmath>
#include <iterator>
#include <stdexcept>

namespace gushchizm {
namespace {

void check(ma_result result, const char* action) {
    if (result != MA_SUCCESS) {
        throw std::runtime_error(std::string(action) + ": " + ma_result_description(result));
    }
}

class FileDecoder final : public Decoder {
    ma_decoder decoder{};
public:
    explicit FileDecoder(const std::filesystem::path& path) {
        tags::read(path, info);
        const auto config = ma_decoder_config_init(ma_format_f32, 2, Rate);
#ifdef _WIN32
        check(ma_decoder_init_file_w(path.c_str(), &config, &decoder), "Open track");
#else
        check(ma_decoder_init_file(path.c_str(), &config, &decoder), "Open track");
#endif
        // The decoder reports its *output* format. Show the original file properties instead.
        ma_uint32 channels{}, rate{};
        if (ma_data_source_get_data_format(decoder.pBackend, nullptr, &channels, &rate,
                                           nullptr, 0) == MA_SUCCESS) {
            info.channels = channels;
            info.sourceRate = rate;
        }
        // MP3 length may require a scan. This constructor runs on the decoder worker.
        ma_uint64 length{};
        if (ma_decoder_get_length_in_pcm_frames(&decoder, &length) == MA_SUCCESS)
            info.duration = length;
    }

    ~FileDecoder() override { ma_decoder_uninit(&decoder); }

    std::size_t read(Frame* dst, std::size_t count) override {
        ma_uint64 frames{};
        const auto result = ma_decoder_read_pcm_frames(&decoder, dst, count, &frames);
        if (result != MA_AT_END) check(result, "Decode");
        // IEEE-float WAV may contain non-finite samples. Sanitize on the decoder thread.
        for (ma_uint64 i=0; i<frames; ++i) {
            if (!std::isfinite(dst[i].l)) dst[i].l=0;
            if (!std::isfinite(dst[i].r)) dst[i].r=0;
        }
        return static_cast<std::size_t>(frames);
    }

    void seek(Frames position) override {
        if (info.duration) position = std::min(position, info.duration);
        check(ma_decoder_seek_to_pcm_frame(&decoder, position), "Seek");
    }
};

class Device final : public Output {
    ma_device device{};
    Pull pull;
    void* context;

    static void render(ma_device* dev, void* output, const void*, ma_uint32 frames) noexcept {
        auto& self = *static_cast<Device*>(dev->pUserData);
        self.pull(self.context, static_cast<Frame*>(output), frames);
    }

public:
    Device(Pull callback, void* user) : pull(callback), context(user) {
        auto config = ma_device_config_init(ma_device_type_playback);
        config.playback.format = ma_format_f32;
        config.playback.channels = 2;
        config.sampleRate = Rate;
        config.periodSizeInMilliseconds = 10;
        config.dataCallback = render;
        config.pUserData = this;

        // A missing physical output must not turn into a silently running null device.
#ifdef _WIN32
        constexpr ma_backend backends[] = {ma_backend_wasapi, ma_backend_dsound, ma_backend_winmm};
#elif defined(__APPLE__)
        constexpr ma_backend backends[] = {ma_backend_coreaudio};
#else
        constexpr ma_backend backends[] = {ma_backend_pulseaudio, ma_backend_alsa};
#endif
        check(ma_device_init_ex(backends, static_cast<ma_uint32>(std::size(backends)),
                                nullptr, &config, &device), "Open audio output");
        const auto result = ma_device_start(&device);
        if (result != MA_SUCCESS) {
            ma_device_uninit(&device);
            check(result, "Start playback");
        }
    }

    ~Device() override { ma_device_uninit(&device); }
};

} // namespace

std::unique_ptr<Decoder> openFile(const std::filesystem::path& path) {
    switch (codec(path)) {
    case Codec::Builtin: return std::make_unique<FileDecoder>(path);
    case Codec::Ogg: return openOgg(path);
    case Codec::Tracker: return openTracker(path);
#if defined(_WIN32) || defined(__APPLE__) || defined(__linux__)
    case Codec::Media: return openMedia(path);
#endif
    default: throw std::runtime_error("Unsupported audio format");
    }
}

std::unique_ptr<Output> openOutput(Pull pull, void* context) {
    return std::make_unique<Device>(pull, context);
}

} // namespace gushchizm
