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

// UE Extended persists SelectedProfile as a one-based index. Older builds
// start on preset 1. Never borrow the brightness of an inactive profile.
struct Brightness {
    Nits nits;
    int profile;
    bool fallback;
};
template<class Read>
Brightness Settings(Read read) {
    constexpr const char* sections[]{"renodx-preset1","renodx-preset2","renodx-preset3"};
    int profile = 1;
    const bool known = read("renodx", "SelectedProfile", profile) && profile >= 1 && profile <= 3;
    if (!known) profile = 1;
    Nits value;
    read(sections[profile-1], "ToneMapGameNits", value.white);
    read(sections[profile-1], "ToneMapPeakNits", value.peak);
    const bool fallback = !known || !value.Valid();
    if (!(value.white > 0 && value.white <= 10000)) value.white = 203.f;
    if (!(value.peak >= value.white && value.peak <= 10000))
        value.peak = value.white > 1000 ? value.white : 1000.f;
    return {value, profile, fallback};
}

enum Format : int { SDR = 1, HDR = 2, EXR = 4, All = SDR | HDR | EXR };

enum class Result { ready, saved, cancelled, busy, unsupported, album_unavailable, failed, kept_original, exr_not_moved, cleanup_failed };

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
    std::vector<float> linear;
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
    int formats = All;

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
    bool TimedOut(uint64_t now) const {
        return state.load() < State::preview && now - started >= 30000;
    }
    bool Active(uint64_t now) const {
        return !TimedOut(now) && state.load() < State::confirmed;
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
    // Only the game thread publishes formats. The worker reads them after confirmation.
    bool Confirm(int selected = All) {
        if (!HasCandidate() || selected <= 0 || selected > All) return false;
        formats = selected;
        auto expected = State::candidate;
        return state.compare_exchange_strong(expected, State::confirmed);
    }
    int Formats() const { return formats; }
    bool Confirmed() const { return state.load() == State::confirmed; }
    bool Discard() {
        auto expected = State::preview;
        return state.compare_exchange_strong(expected, State::discarded);
    }
    bool Discarded() const { return state.load() == State::discarded; }
};

Result Prepare(const std::filesystem::path& source, Nits nits, Frame* frame, Preview* preview);
std::filesystem::path AlbumFolder();
bool DiscardTemporary(const Frame& frame);
Result CapturePhoto(const std::filesystem::path& source, Nits nits, PreviewRequest& request,
                    const std::filesystem::path& album);
}
