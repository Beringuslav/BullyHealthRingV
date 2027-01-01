#include "bhrv/health_meter_color.hpp"

#include <cassert>
#include <cmath>

using namespace bhrv;

static bool Same(const Rgba8& a, const Rgba8& b)
{
    return a.r == b.r && a.g == b.g && a.b == b.b && a.a == b.a;
}

int main()
{
    constexpr Rgba8 green{ 98, 175, 2, 255 };
    constexpr Rgba8 orange{ 204, 99, 5, 255 };
    constexpr Rgba8 red{ 166, 28, 46, 255 };
    constexpr Rgba8 black{ 0, 0, 0, 255 };
    constexpr Rgba8 armor{ 120, 122, 123, 255 };

    assert(Same(SelectHealthMeterColor(1.0), green));
    assert(Same(SelectHealthMeterColor(2.0 / 3.0), orange));
    assert(Same(SelectHealthMeterColor(1.0 / 3.0), red));
    assert(Same(SelectHealthMeterColor(0.0), black));
    assert(Same(SelectHealthMeterColor(2.0), green));
    assert(Same(SelectHealthMeterColor(-1.0), black));
    assert(Same(SelectHealthMeterColor(std::nan("")), black));
    assert(Same(SelectArmorMeterColor(), armor));

    const auto upperMid = SelectHealthMeterColor(5.0 / 6.0);
    assert(upperMid.r == 151 && upperMid.g == 137 && upperMid.b == 4);
    const auto middleMid = SelectHealthMeterColor(0.5);
    assert(middleMid.r == 185 && middleMid.g == 64 && middleMid.b == 26);
    const auto lowerMid = SelectHealthMeterColor(1.0 / 6.0);
    assert(lowerMid.r == 83 && lowerMid.g == 14 && lowerMid.b == 23);

    assert(NormalizeHealth(50.0, 100.0) == 0.5);
    assert(NormalizeArmor(25.0, 100.0) == 0.25);
    assert(NormalizeMeter(150.0, 100.0) == 1.0);
    assert(NormalizeMeter(-1.0, 100.0) == 0.0);
    assert(NormalizeMeter(50.0, 0.0) == 0.0);
    assert(NormalizeMeter(std::nan(""), 100.0) == 0.0);
    return 0;
}
