#pragma once
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <string>

namespace gushchizm {
constexpr unsigned Rate = 48000;
struct Frame { float l = 0, r = 0; };
static_assert(sizeof(Frame)==2*sizeof(float));
using Frames = std::uint64_t;
struct Info {
    Frames duration = 0;  // 48 kHz frames, zero if unknown
    unsigned sourceRate = Rate;
    unsigned channels = 2;
    std::string title, artist;  // UTF-8, optional
};
struct Decoder {
    Info info;
    virtual ~Decoder() = default;
    virtual std::size_t read(Frame* dst, std::size_t count) = 0; // 0 at EOF
    virtual void seek(Frames position) = 0;
};
struct Output {
    virtual ~Output() = default;  // stop callbacks before returning
};
using Pull = void(*)(void*, Frame*, std::size_t) noexcept;
// Called only on the decoder worker. Throw std::runtime_error on failure.
std::unique_ptr<Decoder> openFile(const std::filesystem::path& path);
std::unique_ptr<Decoder> openOgg(const std::filesystem::path& path);
std::unique_ptr<Decoder> openTracker(const std::filesystem::path& path);
std::unique_ptr<Decoder> openMedia(const std::filesystem::path& path);
// Called on main thread. Return an active device, or throw std::runtime_error.
std::unique_ptr<Output> openOutput(Pull pull, void* context);
}
