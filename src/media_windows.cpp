#include "platform.hpp"
#include "tags.hpp"
#include "miniaudio.h"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <mfapi.h>
#include <mfidl.h>
#include <mfreadwrite.h>
#include <wrl/client.h>

#include <bit>
#include <cmath>
#include <cstdio>
#include <cwchar>
#include <limits>
#include <stdexcept>

namespace gushchizm {
namespace {
using Microsoft::WRL::ComPtr;
constexpr DWORD audio = MF_SOURCE_READER_FIRST_AUDIO_STREAM;
constexpr Frames ticksPerSecond = 10'000'000; // Media Foundation uses 100 ns units.

void check(HRESULT hr, const char* action) {
    if (SUCCEEDED(hr)) return;
    char code[16]{};
    std::snprintf(code, sizeof(code), " (0x%08lX)", static_cast<unsigned long>(hr));
    throw std::runtime_error(std::string(action) + code);
}

Frames fromTicks(Frames ticks, unsigned rate) {
    return ticks / ticksPerSecond * rate +
           (ticks % ticksPerSecond * rate + ticksPerSecond / 2) / ticksPerSecond;
}

// Windows N and Server installations can lack Media Foundation. Other formats
// must still work, so resolve the entry points only when this decoder is used.
struct SystemLibrary {
    HMODULE handle;
    explicit SystemLibrary(const wchar_t* name)
        : handle(LoadLibraryExW(name, nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32)) {
        if (!handle) throw std::runtime_error("AAC/ALAC requires the Windows Media Feature Pack");
    }
    ~SystemLibrary() { FreeLibrary(handle); }
    SystemLibrary(const SystemLibrary&) = delete;
    SystemLibrary& operator=(const SystemLibrary&) = delete;

    template<class T> T get(const char* name) const {
        auto address = GetProcAddress(handle, name);
        if (!address) throw std::runtime_error(std::string("Missing Media Foundation API: ") + name);
        return std::bit_cast<T>(address);
    }
};

struct MediaSession {
    SystemLibrary platform{L"mfplat.dll"}, readWrite{L"mfreadwrite.dll"};
    decltype(&MFShutdown) stop = platform.get<decltype(&MFShutdown)>("MFShutdown");

    MediaSession() {
        const auto start = platform.get<decltype(&MFStartup)>("MFStartup");
        check(CoInitializeEx(nullptr, COINIT_MULTITHREADED), "Initialize decoder COM");
        const auto hr = start(MF_VERSION, MFSTARTUP_LITE);
        if (FAILED(hr)) CoUninitialize();
        check(hr, "Start Media Foundation");
    }
    ~MediaSession() {
        stop();
        CoUninitialize();
    }

    ComPtr<IMFSourceReader> open(const std::filesystem::path& path) const {
        ComPtr<IMFSourceReader> reader;
        if (_wcsicmp(path.extension().c_str(), L".alac") == 0) {
            // A renamed M4A needs an MP4 content hint instead of its nonstandard suffix.
            ComPtr<IMFByteStream> bytes;
            const auto file = platform.get<decltype(&MFCreateFile)>("MFCreateFile");
            check(file(MF_ACCESSMODE_READ, MF_OPENMODE_FAIL_IF_NOT_EXIST, MF_FILEFLAGS_NONE,
                       path.c_str(), &bytes), "Open ALAC file");
            ComPtr<IMFAttributes> attrs;
            check(bytes.As(&attrs), "Read ALAC stream attributes");
            check(attrs->SetString(MF_BYTESTREAM_CONTENT_TYPE, L"audio/mp4"), "Set MP4 stream type");
            const auto create = readWrite.get<decltype(&MFCreateSourceReaderFromByteStream)>(
                "MFCreateSourceReaderFromByteStream");
            check(create(bytes.Get(), nullptr, &reader), "Open Apple Lossless stream");
        } else {
            const auto create = readWrite.get<decltype(&MFCreateSourceReaderFromURL)>(
                "MFCreateSourceReaderFromURL");
            check(create(path.c_str(), nullptr, &reader), "Open AAC/M4A file");
        }
        check(reader->SetStreamSelection(MF_SOURCE_READER_ALL_STREAMS, FALSE), "Disable other streams");
        check(reader->SetStreamSelection(audio, TRUE), "Select audio stream");
        ComPtr<IMFMediaType> type;
        check(platform.get<decltype(&MFCreateMediaType)>("MFCreateMediaType")(&type), "Create audio type");
        check(type->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Audio), "Set audio type");
        check(type->SetGUID(MF_MT_SUBTYPE, MFAudioFormat_Float), "Set float audio");
        if (FAILED(reader->SetCurrentMediaType(audio, nullptr, type.Get()))) {
            check(type->SetGUID(MF_MT_SUBTYPE, MFAudioFormat_PCM), "Set PCM audio");
            check(reader->SetCurrentMediaType(audio, nullptr, type.Get()), "No compatible AAC/ALAC decoder");
        }
        return reader;
    }
};

class MediaDecoder final : public Decoder {
    MediaSession session; // Destroy the reader before shutting down MF and COM.
    const std::filesystem::path source;
    ComPtr<IMFSourceReader> reader;
    ComPtr<IMFMediaBuffer> pending;
    ma_data_converter converter{};
    unsigned stride = 0;
    DWORD offset = 0;
    LONGLONG seekTime = 0;
    bool ended = false;

    // Request native PCM and use the same mixing/resampling as the other decoders.
    void configure() {
        ComPtr<IMFMediaType> type;
        check(reader->GetCurrentMediaType(audio, &type), "Query decoded format");
        GUID subtype{};
        UINT32 rate{}, channels{}, bits{}, align{};
        check(type->GetGUID(MF_MT_SUBTYPE, &subtype), "Query PCM type");
        check(type->GetUINT32(MF_MT_AUDIO_SAMPLES_PER_SECOND, &rate), "Query sample rate");
        check(type->GetUINT32(MF_MT_AUDIO_NUM_CHANNELS, &channels), "Query channels");
        check(type->GetUINT32(MF_MT_AUDIO_BITS_PER_SAMPLE, &bits), "Query sample width");
        check(type->GetUINT32(MF_MT_AUDIO_BLOCK_ALIGNMENT, &align), "Query frame size");
        ma_format format = ma_format_unknown;
        if (subtype == MFAudioFormat_Float && bits == 32) format = ma_format_f32;
        if (subtype == MFAudioFormat_PCM) {
            if (bits == 16) format = ma_format_s16;
            if (bits == 24) format = ma_format_s24;
            if (bits == 32) format = ma_format_s32;
        }
        if (format == ma_format_unknown || !channels || channels > MA_MAX_CHANNELS ||
            !rate || rate > 768000 || align != channels * (bits / 8))
            throw std::runtime_error("Unsupported decoded audio format");

        if (stride) ma_data_converter_uninit(&converter, nullptr);
        stride = 0;
        const auto config = ma_data_converter_config_init(format, ma_format_f32, channels, 2, rate, Rate);
        if (ma_data_converter_init(&config, nullptr, &converter) != MA_SUCCESS)
            throw std::runtime_error("Cannot initialize PCM converter");
        stride = align;
        info.sourceRate = rate;
        info.channels = channels;
    }

    void nextPacket() {
        ComPtr<IMFSample> sample;
        DWORD flags{};
        LONGLONG time{};
        check(reader->ReadSample(audio, 0, nullptr, &flags, &time, &sample), "Decode audio");
        if (flags & MF_SOURCE_READERF_ERROR) throw std::runtime_error("Media Foundation decode error");
        if (flags & MF_SOURCE_READERF_CURRENTMEDIATYPECHANGED) configure();
        ended = (flags & MF_SOURCE_READERF_ENDOFSTREAM) != 0;
        if (!sample) return; // A stream tick or format change can arrive without audio.
        check(sample->ConvertToContiguousBuffer(&pending), "Get decoded PCM");
        DWORD size{};
        check(pending->GetCurrentLength(&size), "Read PCM length");
        if (size % stride) throw std::runtime_error("Truncated PCM frame");
        // Seeking may land at a packet boundary before the requested frame.
        Frames skip = 0;
        if (seekTime && time < seekTime)
            skip = fromTicks(Frames(seekTime) - Frames(time), info.sourceRate);
        if (skip >= size / stride) { pending.Reset(); return; }
        offset = static_cast<DWORD>(skip * stride);
        seekTime = 0;
    }

public:
    explicit MediaDecoder(const std::filesystem::path& path) : source(path), reader(session.open(path)) {
        tags::read(path, info);
        PROPVARIANT duration{};
        if (SUCCEEDED(reader->GetPresentationAttribute(MF_SOURCE_READER_MEDIASOURCE,
                                                       MF_PD_DURATION, &duration))) {
            if (duration.vt == VT_UI8) info.duration = fromTicks(duration.uhVal.QuadPart, Rate);
            if (duration.vt == VT_I8 && duration.hVal.QuadPart > 0)
                info.duration = fromTicks(static_cast<Frames>(duration.hVal.QuadPart), Rate);
        }
        PropVariantClear(&duration);
        configure();
    }

    ~MediaDecoder() override {
        if (stride) ma_data_converter_uninit(&converter, nullptr);
    }

    std::size_t read(Frame* dst, std::size_t count) override {
        std::size_t written = 0;
        while (written < count) {
            if (!pending) {
                if (ended) break;
                nextPacket();
                if (!pending) continue;
            }
            BYTE* bytes{};
            DWORD size{};
            check(pending->Lock(&bytes, nullptr, &size), "Lock decoded PCM");
            ma_uint64 in = (size - offset) / stride, out = count - written;
            const auto result = ma_data_converter_process_pcm_frames(
                &converter, bytes + offset, &in, dst + written, &out);
            check(pending->Unlock(), "Unlock decoded PCM");
            if (result != MA_SUCCESS || (!in && !out)) throw std::runtime_error("PCM conversion failed");
            offset += static_cast<DWORD>(in * stride);
            if (offset == size) pending.Reset();
            written += static_cast<std::size_t>(out);
        }
        for (std::size_t i = 0; i < written; ++i) {
            if (!std::isfinite(dst[i].l)) dst[i].l = 0;
            if (!std::isfinite(dst[i].r)) dst[i].r = 0;
        }
        return written;
    }

    void seek(Frames position) override {
        pending.Reset();
        ended = info.duration && position >= info.duration;
        if (ended) return;
        if (position / Rate >= (std::numeric_limits<LONGLONG>::max)() / ticksPerSecond)
            throw std::runtime_error("Seek position out of range");
        PROPVARIANT value{};
        value.vt = VT_I8;
        value.hVal.QuadPart = static_cast<LONGLONG>(position / Rate * ticksPerSecond +
                                                   position % Rate * ticksPerSecond / Rate);
        if (FAILED(reader->SetCurrentPosition(GUID_NULL, value))) {
            // Unindexed streams can still seek by decoding from the beginning.
            reader.Reset();
            reader = session.open(source);
            configure();
        } else if (ma_data_converter_reset(&converter) != MA_SUCCESS) {
            throw std::runtime_error("Reset PCM converter failed");
        }
        seekTime = value.hVal.QuadPart;
    }
};
} // namespace

std::unique_ptr<Decoder> openMedia(const std::filesystem::path& path) {
    return std::make_unique<MediaDecoder>(path);
}
} // namespace gushchizm
