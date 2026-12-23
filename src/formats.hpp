#pragma once
#include <cctype>
#include <filesystem>
#include <string>

namespace gushchizm {
namespace fs = std::filesystem;
inline std::string utf(const fs::path& path) {
    auto u = path.u8string();
    return {reinterpret_cast<const char*>(u.data()), u.size()};
}

inline std::string format(const fs::path& path) {
    if (path.empty()) return "SYNTH";
    auto ext = utf(path.extension());
    if (!ext.empty()) ext.erase(0, 1);
    for (auto& ch : ext) ch = char(std::toupper(static_cast<unsigned char>(ch)));
    return ext;
}

enum class Codec { Builtin, Ogg, Media, Tracker, Unknown };

// The browser, queue, and decoder must agree on which files are playable.
inline Codec codec(const fs::path& path) {
    const auto ext = format(path);
    if (ext == "WAV" || ext == "MP3" || ext == "FLAC" || ext == "AIF" || ext == "AIFF" || ext == "AIFC")
        return Codec::Builtin;
    if (ext == "OGG" || ext == "OGA" || ext == "OPUS") return Codec::Ogg;
    if (ext == "MOD" || ext == "XM" || ext == "S3M" || ext == "IT") return Codec::Tracker;
#if defined(_WIN32) || defined(__APPLE__) || defined(__linux__)
    if (ext == "M4A" || ext == "AAC" || ext == "ALAC") return Codec::Media;
#endif
    return Codec::Unknown;
}

inline bool supported(const fs::path& path) {
    return codec(path) != Codec::Unknown;
}
} // namespace gushchizm
