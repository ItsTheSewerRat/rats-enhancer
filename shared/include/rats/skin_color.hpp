// SPDX-License-Identifier: MIT
#pragma once
#include <reshade_api.hpp>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <vector>

namespace rats::ui::skin {
namespace api = reshade::api;

// ReShade's ImGui pixel shader encodes the vertex color, then multiplies
// it by the texture sample. A white vertex already supplies paper white.
struct OverlayOutput {
    api::color_space space = api::color_space::srgb;
    float nits = 0;

    static OverlayOutput Resolve(api::color_space display, uint32_t override_space, float brightness) {
        if (override_space >= uint32_t(api::color_space::srgb) && override_space <= uint32_t(api::color_space::hdr10_hlg))
            display = static_cast<api::color_space>(override_space);
        if (display == api::color_space::scrgb) return {api::color_space::scrgb, 0};
        if (display != api::color_space::hdr10_pq && display != api::color_space::hdr10_hlg) return {};
        return {display, std::isfinite(brightness) ? std::clamp(brightness, 20.f, 400.f) : 203.f};
    }
    bool operator==(const OverlayOutput& other) const {
        return space == other.space && nits == other.nits;
    }
};

OverlayOutput ReadOverlayOutput(api::effect_runtime* runtime);

class ArtworkColors {
    OverlayOutput output_;
    std::vector<uint16_t> transfer_;

    // Normalize PQ/HLG to ReShade's encoded white, not to the display peak.
    void BuildTransfer() {
        const auto encode = [this](double linear) {
            if (output_.space == api::color_space::hdr10_hlg) {
                const double v = linear * output_.nits / 1000.;
                return v <= 1./12. ? std::sqrt(3.*v) :
                    .17883277 * std::log(12.*v - .28466892) + .5599107146263123;
            }
            const double p = std::pow(linear * output_.nits / 10000., 2610./16384.);
            return std::pow((3424. + 2413.*32.*p) / (4096. + 2392.*32.*p), 2523./32.);
        };
        const double white = encode(1.);
        transfer_.resize(65536);
        for (size_t i = 0; i < transfer_.size(); ++i)
            transfer_[i] = static_cast<uint16_t>(encode(i / 65535.) * 65535. / white + .5);
    }

public:
    explicit ArtworkColors(OverlayOutput output = {}) : output_(output) {}
    OverlayOutput Output() const { return output_; }

    // Only the GPU upload changes. Keep the original pixels, IDs and alpha
    // intact for texture selection and for switching back to SDR.
    api::format Prepare(api::format format, api::subresource_data& data, std::vector<uint16_t>& storage) {
        if (output_.space == api::color_space::scrgb)
            return api::format_to_default_typed(format, 1); // Hardware sRGB decode, linear BT.709.
        if (!output_.nits || (format != api::format::b8g8r8a8_unorm && format != api::format::r8g8b8a8_unorm)) return format;
        if (transfer_.empty()) BuildTransfer();
        static const auto linear = [] {
            std::array<float, 256> table{};
            for (size_t i = 0; i < table.size(); ++i) {
                const double v = i / 255.;
                table[i] = static_cast<float>(v <= .04045 ? v / 12.92 : std::pow((v+.055)/1.055, 2.4));
            }
            return table;
        }();
        const auto code = [&](float value) {
            return transfer_[static_cast<unsigned>(value * 65535.f + .5f)];
        };
        const unsigned red = format == api::format::b8g8r8a8_unorm ? 2 : 0;
        const auto* src = static_cast<const uint8_t*>(data.data);
        storage.resize(data.slice_pitch);
        for (size_t i = 0; i < storage.size(); i += 4) {
            const float r = linear[src[i+red]], g = linear[src[i+1]], b = linear[src[i+2-red]];
            // Linear sRGB to BT.2020, before the transfer function.
            storage[i]   = code(.627403915f*r + .329283029f*g + .043313067f*b);
            storage[i+1] = code(.069097288f*r + .919540405f*g + .011362315f*b);
            storage[i+2] = code(.016391439f*r + .088013306f*g + .895595253f*b);
            storage[i+3] = static_cast<uint16_t>(src[i+3] * 257u);
        }
        data = {storage.data(), data.row_pitch * 2, data.slice_pitch * 2};
        return api::format::r16g16b16a16_unorm;
    }
};
} // namespace rats::ui::skin
