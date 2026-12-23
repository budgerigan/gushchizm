#include "platform.hpp"

#include <AudioToolbox/AudioToolbox.h>
#include <CoreFoundation/CoreFoundation.h>
#include <algorithm>
#include <cmath>
#include <limits>
#include <numeric>
#include <stdexcept>
#include <type_traits>

namespace gushchizm {
namespace {

void check(OSStatus result, const char* action) {
    if (result != noErr)
        throw std::runtime_error(std::string(action) + " (AudioToolbox " + std::to_string(result) + ")");
}

std::string tag(CFDictionaryRef tags, CFStringRef key) {
    const auto value = static_cast<CFStringRef>(CFDictionaryGetValue(tags, key));
    char text[4096];
    if (!value || CFGetTypeID(value) != CFStringGetTypeID() ||
        !CFStringGetCString(value, text, sizeof(text), kCFStringEncodingUTF8)) return {};
    for (char* p = text; *p; ++p)
        if (static_cast<unsigned char>(*p) < 32 || *p == 127) *p = ' ';
    return text;
}

class MediaDecoder final : public Decoder {
    std::unique_ptr<std::remove_pointer_t<ExtAudioFileRef>, decltype(&ExtAudioFileDispose)>
        file{nullptr, ExtAudioFileDispose};
    bool ended = false;

    void readTags() {
        AudioFileID audio{};
        UInt32 size = sizeof(audio);
        if (ExtAudioFileGetProperty(file.get(), kExtAudioFileProperty_AudioFile, &size, &audio)) return;
        CFDictionaryRef tags{};
        size = sizeof(tags);
        if (AudioFileGetProperty(audio, kAudioFilePropertyInfoDictionary, &size, &tags) || !tags) return;
        std::unique_ptr<std::remove_pointer_t<CFDictionaryRef>, decltype(&CFRelease)> owner(tags, CFRelease);
        info.title = tag(tags, CFSTR(kAFInfoDictionary_Title));
        info.artist = tag(tags, CFSTR(kAFInfoDictionary_Artist));
    }

public:
    explicit MediaDecoder(const std::filesystem::path& path) {
        const auto url = CFURLCreateFromFileSystemRepresentation(nullptr,
            reinterpret_cast<const UInt8*>(path.c_str()), static_cast<CFIndex>(path.native().size()), false);
        if (!url) throw std::runtime_error("Invalid audio path");
        ExtAudioFileRef opened{};
        const auto status = ExtAudioFileOpenURL(url, &opened);
        CFRelease(url);
        check(status, "Open audio file");
        file.reset(opened);

        AudioStreamBasicDescription source{};
        UInt32 size = sizeof(source);
        check(ExtAudioFileGetProperty(opened, kExtAudioFileProperty_FileDataFormat, &size, &source),
              "Read audio format");
        if (!(source.mSampleRate >= 1 && source.mSampleRate <= 768000) || !source.mChannelsPerFrame)
            throw std::runtime_error("Invalid audio format");
        info.sourceRate = static_cast<unsigned>(std::lround(source.mSampleRate));
        info.channels = source.mChannelsPerFrame;
        SInt64 length{};
        size = sizeof(length);
        if (!ExtAudioFileGetProperty(opened, kExtAudioFileProperty_FileLengthFrames, &size, &length)
            && length > 0) {
            const double frames = std::round(static_cast<double>(length) * Rate / source.mSampleRate);
            if (frames < static_cast<double>(std::numeric_limits<Frames>::max()))
                info.duration = static_cast<Frames>(frames);
        }
        readTags();

        // AudioToolbox decodes, resamples and mixes into interleaved stereo, including mono sources.
        constexpr AudioStreamBasicDescription output{
            Rate, kAudioFormatLinearPCM, kAudioFormatFlagsNativeFloatPacked,
            sizeof(Frame), 1, sizeof(Frame), 2, 32, 0
        };
        check(ExtAudioFileSetProperty(opened, kExtAudioFileProperty_ClientDataFormat,
                                      sizeof(output), &output), "Configure audio decoder");
    }

    std::size_t read(Frame* dst, std::size_t count) override {
        if (ended || !count) return 0;
        constexpr auto maxFrames = std::numeric_limits<UInt32>::max() / sizeof(Frame);
        UInt32 n = static_cast<UInt32>(std::min(count, maxFrames));
        AudioBufferList buffers{1, {{2, static_cast<UInt32>(n * sizeof(Frame)), dst}}};
        check(ExtAudioFileRead(file.get(), &n, &buffers), "Decode audio");
        ended = n == 0;
        for (UInt32 i = 0; i < n; ++i) {
            if (!std::isfinite(dst[i].l)) dst[i].l = 0;
            if (!std::isfinite(dst[i].r)) dst[i].r = 0;
        }
        return n;
    }

    void seek(Frames position) override {
        ended = info.duration && position >= info.duration;
        if (ended) return;
        // ExtAudioFileSeek takes native samples. Align both clocks, warm the converter,
        // then discard the exact number of 48 kHz frames up to the requested point.
        const unsigned common = std::gcd(Rate, info.sourceRate);
        const unsigned step = Rate / common;
        const Frames block = (position > 2048 ? position - 2048 : 0) / step;
        const unsigned nativeStep = info.sourceRate / common;
        if (block > static_cast<Frames>(std::numeric_limits<SInt64>::max()) / nativeStep)
            throw std::runtime_error("Seek position out of range");
        check(ExtAudioFileSeek(file.get(), static_cast<SInt64>(block * nativeStep)), "Seek audio");
        Frame scratch[512];
        Frames skip = position - block * step;
        while (skip && !ended) skip -= read(scratch, std::min<Frames>(skip, 512));
    }
};
} // namespace

std::unique_ptr<Decoder> openMedia(const std::filesystem::path& path) {
    return std::make_unique<MediaDecoder>(path);
}
} // namespace gushchizm
