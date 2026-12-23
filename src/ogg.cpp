#include "platform.hpp"
#include "miniaudio.h"
#include <opusfile.h>
#include <vorbis/vorbisfile.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <stdexcept>
#include <vector>

namespace gushchizm {
namespace {
using File = std::unique_ptr<std::FILE, decltype(&std::fclose)>;
File openStream(const std::filesystem::path& path) {
#ifdef _WIN32
    return File(_wfopen(path.c_str(), L"rb"), std::fclose);
#else
    return File(std::fopen(path.c_str(), "rb"), std::fclose);
#endif
}

std::string comment(const char* value) {
    std::string result;
    if (value) {
        while (*value && result.size() < 8192) {
            unsigned char c = *value++;
            result += c < 32 || c == 127 ? ' ' : static_cast<char>(c);
        }
    }
    return result;
}

class OpusDecoder final : public Decoder {
    File file;
    std::unique_ptr<OggOpusFile, decltype(&op_free)> stream;
public:
    OpusDecoder(File source, OggOpusFile* handle) : file(std::move(source)), stream(handle, op_free) {
        const auto length = op_pcm_total(handle, -1);
        if (length <= 0) throw std::runtime_error("Invalid Opus duration");
        info.duration = length; // libopusfile decodes and seeks in 48 kHz frames.
        info.channels = op_head(handle, 0)->channel_count;
        if (const auto* tags = op_tags(handle, 0)) {
            info.title = comment(opus_tags_query(tags, "TITLE", 0));
            info.artist = comment(opus_tags_query(tags, "ARTIST", 0));
        }
    }

    std::size_t read(Frame* dst, std::size_t count) override {
        std::size_t written = 0;
        while (written < count) {
            const int capacity = static_cast<int>(std::min<std::size_t>(count - written, 8192));
            const int n = op_read_float_stereo(stream.get(), &dst[written].l, 2 * capacity);
            if (n == OP_HOLE) continue;
            if (n < 0) throw std::runtime_error("Opus decoding failed");
            if (!n) break;
            written += n;
        }
        return written;
    }

    void seek(Frames position) override {
        if (op_pcm_seek(stream.get(), std::min(position, info.duration)) != 0)
            throw std::runtime_error("Opus seek failed");
    }
};

struct VorbisStream {
    File file;
    OggVorbis_File handle{};
    explicit VorbisStream(File source) : file(std::move(source)) {
        if (ov_open_callbacks(file.get(), &handle, nullptr, 0, OV_CALLBACKS_NOCLOSE) != 0)
            throw std::runtime_error("Expected Ogg Vorbis or Opus");
    }
    ~VorbisStream() { ov_clear(&handle); }
};

class VorbisDecoder final : public Decoder {
    VorbisStream stream;
    ma_data_converter converter{};
    std::vector<float> input;
    std::size_t offset = 0, size = 0;
    Frames sourceLength = 0;

    bool refill() {
        float** data{};
        int section = 0;
        long n;
        do {
            n = ov_read_float(&stream.handle, &data, 2048, &section);
        } while (n == OV_HOLE);
        if (n < 0) throw std::runtime_error("Vorbis decoding failed");
        if (!n) return false;
        offset = 0;
        size = static_cast<std::size_t>(n);
        for (unsigned c = 0; c < info.channels; ++c) {
            for (std::size_t i = 0; i < size; ++i) {
                float value = data[c][i];
                input[i * info.channels + c] = std::isfinite(value) ? value : 0.f;
            }
        }
        return true;
    }

public:
    explicit VorbisDecoder(File source) : stream(std::move(source)) {
        auto* handle = &stream.handle;
        const auto* meta = ov_info(handle, 0);
        const auto frames = ov_pcm_total(handle, -1);
        if (!meta || meta->rate <= 0 || meta->rate > 768000 ||
            meta->channels < 1 || meta->channels > MA_MAX_CHANNELS || frames <= 0)
            throw std::runtime_error("Invalid Vorbis stream");
        info.channels = static_cast<unsigned>(meta->channels);
        info.sourceRate = static_cast<unsigned>(meta->rate);
        for (int i = 1; i < ov_streams(handle); ++i) {
            const auto* link = ov_info(handle, i);
            if (!link || link->rate != meta->rate || link->channels != meta->channels)
                throw std::runtime_error("Vorbis format changes mid-stream");
        }
        sourceLength = frames;
        info.duration = sourceLength / info.sourceRate * Rate +
                        (sourceLength % info.sourceRate * Rate + info.sourceRate - 1) / info.sourceRate;
        if (auto* tags = ov_comment(handle, 0)) {
            info.title = comment(vorbis_comment_query(tags, "TITLE", 0));
            info.artist = comment(vorbis_comment_query(tags, "ARTIST", 0));
        }

        input.resize(info.channels * 2048);
        auto config = ma_data_converter_config_init(ma_format_f32, ma_format_f32, info.channels, 2, info.sourceRate, Rate);
        ma_channel map[MA_MAX_CHANNELS]{};
        ma_channel_map_init_standard(ma_standard_channel_map_vorbis, map, MA_MAX_CHANNELS, info.channels);
        config.pChannelMapIn = map;
        if (ma_data_converter_init(&config, nullptr, &converter) != MA_SUCCESS)
            throw std::runtime_error("Cannot initialize Vorbis resampler");
    }

    ~VorbisDecoder() override { ma_data_converter_uninit(&converter, nullptr); }

    std::size_t read(Frame* dst, std::size_t count) override {
        std::size_t written = 0;
        while (written < count) {
            if (offset == size && !refill()) break;
            ma_uint64 in = size - offset, out = count - written;
            const auto result = ma_data_converter_process_pcm_frames(
                &converter, input.data() + offset * info.channels, &in, dst + written, &out);
            if (result != MA_SUCCESS || (!in && !out)) throw std::runtime_error("Vorbis resampling failed");
            offset += static_cast<std::size_t>(in);
            written += static_cast<std::size_t>(out);
        }
        return written;
    }

    void seek(Frames position) override {
        const auto frame = position >= info.duration ? sourceLength :
            position / Rate * info.sourceRate + position % Rate * info.sourceRate / Rate;
        if (ov_pcm_seek(&stream.handle, frame) || ma_data_converter_reset(&converter) != MA_SUCCESS)
            throw std::runtime_error("Vorbis seek failed");
        offset = size = 0;
    }
};
} // namespace

std::unique_ptr<Decoder> openOgg(const std::filesystem::path& path) {
    auto file = openStream(path);
    if (!file) throw std::runtime_error("Cannot open Ogg file");
    // Ogg is a container. Both .ogg and .opus can carry an Opus stream.
    static const OpusFileCallbacks callbacks{
        [](void* f, unsigned char* data, int bytes) -> int {
            auto* in = static_cast<std::FILE*>(f);
            const auto n = std::fread(data, 1, bytes, in);
            return std::ferror(in) ? -1 : static_cast<int>(n);
        },
        [](void* f, opus_int64 offset, int mode) {
#ifdef _WIN32
            return _fseeki64(static_cast<std::FILE*>(f), offset, mode);
#else
            return fseeko(static_cast<std::FILE*>(f), offset, mode);
#endif
        },
        [](void* f) -> opus_int64 {
#ifdef _WIN32
            return _ftelli64(static_cast<std::FILE*>(f));
#else
            return ftello(static_cast<std::FILE*>(f));
#endif
        }, nullptr
    };
    if (auto* handle = op_open_callbacks(file.get(), &callbacks, nullptr, 0, nullptr))
        return std::make_unique<OpusDecoder>(std::move(file), handle);
    std::rewind(file.get());
    return std::make_unique<VorbisDecoder>(std::move(file));
}
} // namespace gushchizm
