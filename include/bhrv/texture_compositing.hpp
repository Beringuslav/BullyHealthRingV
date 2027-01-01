#pragma once

#include "bhrv/health_meter_color.hpp"

#include <cstdint>

namespace bhrv
{
    // Mirrors the fixed-function texture * vertex-colour modulation used
    // by the original RenderWare renderer. White pixels take the tint,
    // black distress marks remain black, and source alpha is retained
    // when the tint alpha is fully opaque.
    inline Rgba8 ModulateTextureSample(
        const Rgba8& sample,
        const Rgba8& vertexTint) noexcept
    {
        const auto modulate = [](std::uint8_t channel, std::uint8_t tint) {
            return static_cast<std::uint8_t>(
                (static_cast<unsigned int>(channel) * tint + 127u) / 255u);
        };

        return {
            modulate(sample.r, vertexTint.r),
            modulate(sample.g, vertexTint.g),
            modulate(sample.b, vertexTint.b),
            modulate(sample.a, vertexTint.a)
        };
    }

    inline constexpr Rgba8 OpaqueWhiteTint{ 255, 255, 255, 255 };
}
