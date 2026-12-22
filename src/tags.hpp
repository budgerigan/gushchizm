#pragma once
#include "platform.hpp"

#include <algorithm>
#include <cctype>
#include <fstream>
#include <string_view>

namespace gushchizm::tags {

// Best effort. Unknown or oversized tags leave the file name as the display fallback.
// Never load a cover image into memory just to get a title.
inline unsigned byte(char c) { return static_cast<unsigned char>(c); }
inline unsigned big(const char* p, int n, int bits = 8) {
    unsigned v = 0;
    for (int i = 0; i < n; ++i) v = (v << bits) | (byte(p[i]) & ((1u << bits) - 1));
    return v;
}

inline void appendUtf8(std::string& out, unsigned cp) {
    if (cp >= 0xD800 && cp <= 0xDFFF) cp = 0xFFFD;
    if (cp < 128) {
        out += static_cast<char>(cp);
        return;
    }
    const int n = (cp < 0x800 ? 1 : cp < 0x10000 ? 2 : 3);
    const unsigned lead = (n == 1 ? 0xC0u : n == 2 ? 0xE0u : 0xF0u);
    out += static_cast<char>(lead | (cp >> (6 * n)));
    for (int i = n - 1; i >= 0; --i) out += static_cast<char>(0x80 | ((cp >> (6 * i)) & 63));
}

inline std::string id3Text(std::string_view s) {
    if (s.empty()) return {};
    const unsigned encoding = byte(s.front());
    s.remove_prefix(1);
    if (encoding == 3) return std::string(s.substr(0, s.find('\0')));
    std::string out;
    if (encoding == 0) {
        for (char c : s) {
            if (!c) break;
            appendUtf8(out, byte(c));
        }
    } else if (encoding == 1 || encoding == 2) {
        const bool le = s.starts_with("\xFF\xFE");
        if (le || s.starts_with("\xFE\xFF")) s.remove_prefix(2);
        auto word = [&](std::size_t i) {
            return (byte(s[i + (le ? 1 : 0)]) << 8) | byte(s[i + (le ? 0 : 1)]);
        };
        for (std::size_t i = 0; i + 1 < s.size(); i += 2) {
            auto cp = word(i);
            if (!cp) break;
            if (cp >= 0xD800 && cp <= 0xDBFF && i + 3 < s.size()) {
                const auto low = word(i + 2);
                if (low >= 0xDC00 && low <= 0xDFFF) {
                    cp = 0x10000 + ((cp - 0xD800) << 10) + (low - 0xDC00);
                    i += 2;
                }
            }
            appendUtf8(out, cp);
        }
    }
    return out;
}

inline void id3(std::ifstream& file, Info& info) {
    char h[10];
    file.seekg(0);
    if (!file.read(h, 10) || (h[3] != 3 && h[3] != 4) || (h[5] & 0xC0)) return;
    const int bits = h[3] == 4 ? 7 : 8;
    unsigned left = big(h + 6, 4, 7);
    for (int i = 0; i < 2048 && left >= 10 && file.read(h, 10); ++i) {
        const std::string_view key(h, 4);
        const auto size = big(h + 4, 4, bits);
        if (!size || size > left - 10) return;
        left -= size + 10;
        if ((key == "TIT2" || key == "TPE1") && !h[9] && size <= 8192) {
            std::string data(size, '\0');
            if (!file.read(data.data(), size)) return;
            (key == "TIT2" ? info.title : info.artist) = id3Text(data);
            if (!info.title.empty() && !info.artist.empty()) return;
        } else {
            file.seekg(size, std::ios::cur);
        }
    }
}

inline unsigned little(const char* p) {
    return byte(p[0]) | (byte(p[1]) << 8) | (byte(p[2]) << 16) | (byte(p[3]) << 24);
}

inline void flac(std::ifstream& file, Info& info) {
    char h[4];
    for (int i = 0; i < 256 && file.read(h, 4); ++i) {
        const auto size = big(h + 1, 3);
        if ((h[0] & 127) == 4) {
            // Vorbis comment lengths are little-endian inside a big-endian block.
            if (size < 8 || !file.read(h, 4)) return;
            const auto vendor = little(h);
            if (vendor > size - 8 || !file.seekg(vendor, std::ios::cur) || !file.read(h, 4)) return;
            unsigned left = size - 8 - vendor;
            const auto count = std::min(little(h), 2048u);
            for (unsigned j = 0; j < count && left >= 4 && file.read(h, 4); ++j) {
                const auto n = little(h);
                if (n > left - 4) return;
                left -= 4 + n;
                if (n > 8192) {
                    file.seekg(n, std::ios::cur);
                    continue;
                }
                std::string entry(n, '\0');
                if (!file.read(entry.data(), n)) return;
                auto sep = entry.find('=');
                if (sep == std::string::npos) continue;
                auto key = entry.substr(0, sep);
                for (auto& c : key) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
                if (key == "TITLE") info.title = entry.substr(sep + 1);
                if (key == "ARTIST") info.artist = entry.substr(sep + 1);
                if (!info.title.empty() && !info.artist.empty()) return;
            }
            return;
        }
        if (h[0] & 128) return;
        file.seekg(size, std::ios::cur);
    }
}

inline void read(const std::filesystem::path& path, Info& info) {
    std::ifstream file(path, std::ios::binary);
    char magic[4];
    if (!file.read(magic, 4)) return;
    if (std::string_view(magic, 3) == "ID3") id3(file, info);
    if (std::string_view(magic, 4) == "fLaC") flac(file, info);
    for (auto* text : {&info.title, &info.artist}) {
        for (char& c : *text) if (byte(c) < 32 || byte(c) == 127) c = ' ';
    }
}

} // namespace gushchizm::tags
