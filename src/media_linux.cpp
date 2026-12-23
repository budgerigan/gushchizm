#include "platform.hpp"

extern "C" {
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <libavutil/channel_layout.h>
#include <libavutil/error.h>
#include <libswresample/swresample.h>
}

#include <algorithm>
#include <cmath>
#include <limits>
#include <stdexcept>
#include <vector>

namespace gushchizm {
namespace {
constexpr AVRational clock48k{1, Rate};

void check(int result, const char* action) {
    if (result >= 0) return;
    char message[AV_ERROR_MAX_STRING_SIZE]{};
    av_strerror(result, message, sizeof(message));
    throw std::runtime_error(std::string(action) + ": " + message);
}

template<class T, void (*release)(T**)>
struct Free {
    void operator()(T* ptr) const { release(&ptr); }
};

std::string tag(const AVDictionary* metadata, const char* key) {
    auto entry = av_dict_get(metadata, key, nullptr, 0);
    if (!entry || !entry->value) return {};
    std::string text;
    for (auto p = entry->value; *p && text.size() < 4096; ++p)
        text += static_cast<unsigned char>(*p) < 32 || *p == 127 ? ' ' : *p;
    return text;
}

class MediaDecoder final : public Decoder {
    std::unique_ptr<AVFormatContext, Free<AVFormatContext, avformat_close_input>> input;
    std::unique_ptr<AVCodecContext, Free<AVCodecContext, avcodec_free_context>> codec;
    std::unique_ptr<AVPacket, Free<AVPacket, av_packet_free>> packet{av_packet_alloc()};
    std::unique_ptr<AVFrame, Free<AVFrame, av_frame_free>> frame{av_frame_alloc()};
    std::unique_ptr<SwrContext, Free<SwrContext, swr_free>> mixer;
    AVStream* stream = nullptr;
    AVSampleFormat sampleFormat = AV_SAMPLE_FMT_NONE;
    std::vector<Frame> pcm;
    std::size_t offset = 0;
    bool ended = false;

    bool decode() {
        for (;;) {
            const int result = avcodec_receive_frame(codec.get(), frame.get());
            if (result == AVERROR_EOF) return false;
            if (result != AVERROR(EAGAIN)) {
                check(result, "Decode audio");
                return true;
            }
            for (;;) {
                const int next = av_read_frame(input.get(), packet.get());
                if (next == AVERROR_EOF) {
                    check(avcodec_send_packet(codec.get(), nullptr), "Drain decoder");
                    break;
                }
                check(next, "Read audio packet");
                if (packet->stream_index == stream->index) {
                    const int sent = avcodec_send_packet(codec.get(), packet.get());
                    av_packet_unref(packet.get());
                    check(sent, "Submit audio packet");
                    break;
                }
                av_packet_unref(packet.get());
            }
        }
    }

    // A packet, a decoded AVFrame and one player read can all have different lengths.
    bool fill() {
        offset = 0;
        while (!ended) {
            const bool haveFrame = decode();
            if (haveFrame && (frame->ch_layout.nb_channels != static_cast<int>(info.channels) ||
                              frame->sample_rate != static_cast<int>(info.sourceRate) ||
                              frame->format != sampleFormat))
                throw std::runtime_error("Audio format changed during playback");
            const int n = haveFrame ? frame->nb_samples : 0;
            const int capacity = swr_get_out_samples(mixer.get(), n);
            check(capacity, "Size resampled audio");
            pcm.resize(static_cast<std::size_t>(capacity));
            auto dst = reinterpret_cast<uint8_t*>(pcm.data());
            auto src = haveFrame ? const_cast<const uint8_t**>(frame->extended_data) : nullptr;
            const int count = swr_convert(mixer.get(), &dst, capacity, src, n);
            check(count, "Convert audio");
            pcm.resize(static_cast<std::size_t>(count));
            if (count) {
                for (auto& f : pcm) {
                    if (!std::isfinite(f.l)) f.l = 0;
                    if (!std::isfinite(f.r)) f.r = 0;
                }
                return true;
            }
            if (!haveFrame) ended = true; // Decoder and resampler have both drained.
        }
        return false;
    }

public:
    explicit MediaDecoder(const std::filesystem::path& path) {
        if (!packet || !frame) throw std::bad_alloc();
        // Keep FFmpeg diagnostics out of the terminal UI. Errors are surfaced via check().
        av_log_set_level(AV_LOG_QUIET);
        const auto local = std::filesystem::absolute(path);
        AVDictionary* options = nullptr;
        AVFormatContext* opened = nullptr;
        int result = av_dict_set(&options, "protocol_whitelist", "file", 0);
        if (result >= 0) result = av_dict_set(&options, "format_whitelist", "aac,mov", 0);
        if (result >= 0) result = av_dict_set(&options, "codec_whitelist", "aac,alac", 0);
        if (result >= 0) result = avformat_open_input(&opened, local.c_str(), nullptr, &options);
        av_dict_free(&options);
        check(result, "Open AAC/M4A file");
        input.reset(opened);
        check(avformat_find_stream_info(opened, nullptr), "Read audio properties");
        const AVCodec* decoder = nullptr;
        const int index = av_find_best_stream(opened, AVMEDIA_TYPE_AUDIO, -1, -1, &decoder, 0);
        check(index, "Find audio stream");
        stream = opened->streams[index];
        if (decoder->id != AV_CODEC_ID_AAC && decoder->id != AV_CODEC_ID_ALAC)
            throw std::runtime_error("Expected AAC or Apple Lossless audio");
        codec.reset(avcodec_alloc_context3(decoder));
        if (!codec) throw std::bad_alloc();
        check(avcodec_parameters_to_context(codec.get(), stream->codecpar), "Read codec settings");
        codec->pkt_timebase = stream->time_base;
        check(avcodec_open2(codec.get(), decoder, nullptr), "Open audio codec");
        if (codec->sample_rate <= 0 || !av_channel_layout_check(&codec->ch_layout))
            throw std::runtime_error("Invalid source audio format");
        info.sourceRate = static_cast<unsigned>(codec->sample_rate);
        info.channels = static_cast<unsigned>(codec->ch_layout.nb_channels);
        sampleFormat = codec->sample_fmt;
        info.title = tag(opened->metadata, "title");
        info.artist = tag(opened->metadata, "artist");
        if (info.title.empty()) info.title = tag(stream->metadata, "title");
        if (info.artist.empty()) info.artist = tag(stream->metadata, "artist");
        const auto duration = stream->duration > 0
            ? av_rescale_q(stream->duration, stream->time_base, clock48k)
            : av_rescale_q(opened->duration, AVRational{1, AV_TIME_BASE}, clock48k);
        if (duration > 0) info.duration = static_cast<Frames>(duration);

        AVChannelLayout stereo = AV_CHANNEL_LAYOUT_STEREO;
        SwrContext* swr = nullptr;
        check(swr_alloc_set_opts2(&swr, &stereo, AV_SAMPLE_FMT_FLT, Rate, &codec->ch_layout,
                                  sampleFormat, codec->sample_rate, 0, nullptr), "Set audio output");
        mixer.reset(swr);
        check(swr_init(swr), "Start resampler");
    }

    std::size_t read(Frame* dst, std::size_t count) override {
        std::size_t total = 0;
        while (total < count) {
            if (offset == pcm.size() && !fill()) break;
            const auto n = std::min(pcm.size() - offset, count - total);
            std::copy_n(pcm.data() + offset, n, dst + total);
            offset += n;
            total += n;
        }
        return total;
    }

    void seek(Frames position) override {
        pcm.clear();
        offset = 0;
        ended = info.duration && position >= info.duration;
        if (ended) return;
        if (position > static_cast<Frames>(std::numeric_limits<int64_t>::max()))
            throw std::runtime_error("Seek position out of range");

        // Start slightly early so AAC's overlap and the resampler can settle.
        const int64_t anchor = position > Rate ? static_cast<int64_t>(position - Rate) : 0;
        const auto origin = stream->start_time == AV_NOPTS_VALUE ? 0 : stream->start_time;
        const auto stamp = av_rescale_q(anchor, clock48k, stream->time_base);
        check(av_seek_frame(input.get(), stream->index, origin + stamp, AVSEEK_FLAG_BACKWARD), "Seek audio");
        avcodec_flush_buffers(codec.get());
        swr_close(mixer.get());
        check(swr_init(mixer.get()), "Reset resampler");
        if (!position || !fill()) return;
        const auto pts = frame->best_effort_timestamp;
        const auto start = pts == AV_NOPTS_VALUE ? anchor :
            av_rescale_q(pts - origin, stream->time_base, clock48k);
        const auto first = static_cast<Frames>(std::max<int64_t>(start, 0));
        Frames skip = position > first ? position - first : 0;
        while (skip >= pcm.size()) {
            skip -= pcm.size();
            if (!fill()) return;
        }
        offset = static_cast<std::size_t>(skip);
    }
};
} // namespace

std::unique_ptr<Decoder> openMedia(const std::filesystem::path& path) {
    return std::make_unique<MediaDecoder>(path);
}
} // namespace gushchizm
