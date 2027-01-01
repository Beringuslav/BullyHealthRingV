#include "bhrv/texture_compositing.hpp"

#include <cassert>

using namespace bhrv;

int main()
{
    const Rgba8 hudTint{ 40, 180, 90, 255 };

    // White hpfg pixels receive the HUD tint.
    const auto white = ModulateTextureSample(
        Rgba8{ 255, 255, 255, 255 }, hudTint);
    assert(white.r == hudTint.r);
    assert(white.g == hudTint.g);
    assert(white.b == hudTint.b);
    assert(white.a == 255);

    // Black distressed marks stay black after tinting.
    const auto black = ModulateTextureSample(
        Rgba8{ 0, 0, 0, 255 }, hudTint);
    assert(black.r == 0);
    assert(black.g == 0);
    assert(black.b == 0);
    assert(black.a == 255);

    // Semi-transparent hpbg pixels retain their source alpha when drawn
    // with opaque white vertex tint.
    const Rgba8 baseSample{ 255, 255, 255, 96 };
    const auto base = ModulateTextureSample(baseSample, OpaqueWhiteTint);
    assert(base.r == 255 && base.g == 255 && base.b == 255);
    assert(base.a == 96);

    // Source alpha is multiplied only by vertex alpha; with an opaque
    // vertex tint it is not flattened or made fully opaque.
    const auto partial = ModulateTextureSample(
        Rgba8{ 255, 255, 255, 96 }, Rgba8{ 255, 255, 255, 128 });
    assert(partial.a == 48);

    return 0;
}
