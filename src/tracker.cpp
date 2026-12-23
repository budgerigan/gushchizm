#include "platform.hpp"
#include <xmp.h>

#include <algorithm>
#include <fstream>
#include <stdexcept>
#include <type_traits>
#include <vector>

namespace gushchizm {
namespace {

// Keep native Unicode paths on Windows and avoid loading external sample files.
void loadModule(xmp_context context, const std::filesystem::path& path) {
    std::ifstream file(path, std::ios::binary | std::ios::ate);
    const std::streamoff size = file.tellg();
    if (size <= 0) throw std::runtime_error("Cannot read tracker module");
    if (size > 128 * 1024 * 1024) throw std::runtime_error("Tracker module exceeds 128 MiB");
    std::vector<char> bytes(static_cast<std::size_t>(size));
    if (!file.seekg(0).read(bytes.data(), size) ||
        xmp_load_module_from_memory(context, bytes.data(), static_cast<long>(size)) < 0)
        throw std::runtime_error("Invalid or unsupported tracker module");
}

class TrackerDecoder final : public Decoder {
    // xmp_free_context also stops the player and unloads the module.
    std::unique_ptr<std::remove_pointer_t<xmp_context>, decltype(&xmp_free_context)>
        context{xmp_create_context(), xmp_free_context};
    const std::int32_t* samples = nullptr;
    std::size_t available = 0;
    Frames position = 0;

    // Reset the mixer too, so seeks never inherit a fade from the last tick.
    void startPlayer() {
        if (xmp_start_player(context.get(), Rate, XMP_FORMAT_32BIT) < 0)
            throw std::runtime_error("Cannot start tracker player");
        available = 0;
        position = 0;
    }

    // libxmp owns the interleaved stereo buffer until the next tracker tick.
    bool nextTick() {
        const int result = xmp_play_frame(context.get());
        if (result == -XMP_END) return false;
        if (result < 0) throw std::runtime_error("Tracker playback failed");
        xmp_frame_info tick{};
        xmp_get_frame_info(context.get(), &tick);
        if (tick.loop_count || !tick.buffer || tick.buffer_size <= 0) return false;
        samples = static_cast<const std::int32_t*>(tick.buffer);
        available = static_cast<std::size_t>(tick.buffer_size) / (2 * sizeof(*samples));
        return available != 0;
    }

public:
    explicit TrackerDecoder(const std::filesystem::path& path) {
        if (!context) throw std::runtime_error("Cannot create tracker player");
        loadModule(context.get(), path);
        startPlayer();
        xmp_module_info module{};
        xmp_get_module_info(context.get(), &module);
        if (!module.mod || !module.seq_data || module.num_sequences < 1 ||
            module.seq_data[0].duration <= 0)
            throw std::runtime_error("Empty tracker sequence");
        info.duration = Frames(module.seq_data[0].duration) * Rate / 1000;
        info.title = module.mod->name;
    }

    std::size_t read(Frame* dst, std::size_t count) override {
        count = static_cast<std::size_t>(std::min<Frames>(count, info.duration - position));
        std::size_t written = 0;
        while (written < count) {
            if (!available && !nextTick()) {
                position = info.duration;
                break;
            }
            const auto n = std::min(count - written, available);
            constexpr float scale = 1.f / 2147483648.f;
            for (std::size_t i = 0; i < n; ++i) {
                dst[written + i] = {static_cast<float>(samples[0]) * scale,
                                    static_cast<float>(samples[1]) * scale};
                samples += 2;
            }
            written += n;
            available -= n;
            position += n;
        }
        return written;
    }

    void seek(Frames target) override {
        if (target >= info.duration) {
            position = info.duration;
            return;
        }
        // Keep active notes and effects for short forward skips. Bound the work
        // for longer jumps by asking libxmp to locate the containing tick.
        constexpr Frames window = 10 * Rate;
        if (target < position || target - position > window) startPlayer();
        if (target - position > window) {
            if (xmp_seek_time_frame(context.get(), static_cast<int>(target * 1000 / Rate)) < 0)
                throw std::runtime_error("Tracker seek failed");
            xmp_frame_info tick{};
            xmp_get_frame_info(context.get(), &tick);
            position = std::min(target, Frames(tick.time) * Rate / 1000);
            if (target - position > window) throw std::runtime_error("Tracker seek failed");
        }
        while (position < target) {
            if (!available && !nextTick()) {
                position = info.duration;
                break;
            }
            const auto skip = static_cast<std::size_t>(std::min<Frames>(target - position, available));
            samples += 2 * skip;
            available -= skip;
            position += skip;
        }
    }
};

} // namespace

std::unique_ptr<Decoder> openTracker(const std::filesystem::path& path) {
    return std::make_unique<TrackerDecoder>(path);
}

} // namespace gushchizm
