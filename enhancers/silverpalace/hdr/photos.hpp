// SPDX-License-Identifier: MIT
#pragma once
#include <array>
#include <atomic>
#include <cstdint>
#include <filesystem>
#include <utility>
#include <vector>

namespace silverpalace::photos {
struct Nits {
    float white = 0, peak = 0;
    bool Valid() const { return white > 0 && peak >= white && peak <= 10000; }
    bool operator==(const Nits&) const = default;
};

inline bool Eligible(bool renodx, bool hdr, const Nits& nits) {
    return renodx && hdr && nits.Valid();
}

inline Nits Select(const std::array<Nits,3>& presets, int selected, bool* ambiguous = nullptr) {
    Nits first;
    for (const auto& pair : presets) {
        if (!pair.Valid()) continue;
        if (!first.Valid()) first = pair;
        if (pair != first) {
            if (ambiguous) *ambiguous = true;
            return selected >= 1 && selected <= 3 ? presets[selected-1] : Nits{};
        }
    }
    if (ambiguous) *ambiguous = false;
    return first;
}

enum class Result { ready, saved, cancelled, busy, unsupported, sdr, failed, kept_original, exr_not_moved };

// The viewport delegate receives an array of opaque FColor pixels on Windows.
struct Color { uint8_t b, g, r, a; };
static_assert(sizeof(Color) == 4);
struct Preview {
    int32_t width{}, height{};
    std::vector<Color> pixels;
};
struct Frame {
    unsigned width{}, height{};
    std::vector<uint8_t> sdr;
    std::vector<uint16_t> hdr;
    std::filesystem::path source;
    struct FileId {
        uint32_t volume{};
        uint64_t index{}, size{}, written{};
        bool operator==(const FileId&) const = default;
    } original;
};

// Each HDR file gets a separate handoff. Cancelling one capture must not let
// its worker deliver an old image to a new shutter request.
class PreviewRequest {
    enum class State { decoding, publishing, ready, taken, preview, candidate, confirmed, discarded, closed };
    std::atomic<State> state{State::decoding};
    Preview image;

public:
    explicit PreviewRequest(uint64_t timestamp) : started(timestamp) {}
    const uint64_t started;

    // Exactly one producer, on the decoding thread.
    void Publish(Preview&& value) {
        auto expected = State::decoding;
        if (!state.compare_exchange_strong(expected, State::publishing)) return;
        if (value.width <= 0 || value.height <= 0 ||
            size_t(value.width) * value.height != value.pixels.size()) { Cancel(); return; }
        image = std::move(value);
        expected = State::publishing;
        state.compare_exchange_strong(expected, State::ready);
    }

    void Cancel() {
        auto s = state.load();
        while (s < State::confirmed && !state.compare_exchange_weak(s, State::closed)) {}
    }
    bool Active(uint64_t now) const {
        const auto s = state.load();
        return s < State::confirmed && (s >= State::preview || now - started < 15000);
    }
    bool Take(uint64_t now, Preview* pixels) {
        auto expected = State::ready;
        if (!Active(now) || !state.compare_exchange_strong(expected, State::taken)) return false;
        *pixels = std::move(image);
        return true;
    }

    // The game thread acknowledges pixel delivery and the native Save
    // result. The worker alone owns the files and converted image.
    bool Delivered() {
        auto expected = State::taken;
        return state.compare_exchange_strong(expected, State::preview);
    }
    bool AwaitingSave() const { return state.load() == State::preview; }
    bool AlbumCreated() {
        auto expected = State::preview;
        return state.compare_exchange_strong(expected, State::candidate);
    }
    bool HasCandidate() const { return state.load() == State::candidate; }
    bool Confirm() {
        auto expected = State::candidate;
        return state.compare_exchange_strong(expected, State::confirmed);
    }
    bool Confirmed() const { return state.load() == State::confirmed; }
    bool Discard() {
        auto expected = State::preview;
        return state.compare_exchange_strong(expected, State::discarded);
    }
    bool Discarded() const { return state.load() == State::discarded; }
};

Result Prepare(const std::filesystem::path& source, Nits nits, Frame* frame, Preview* preview);
std::filesystem::path AlbumFolder();
Result Save(const Frame& frame, const std::filesystem::path& native);
bool DiscardTemporary(const Frame& frame);
Result CapturePhoto(const std::filesystem::path& source, Nits nits, PreviewRequest& request,
                    const std::filesystem::path& album);
}
