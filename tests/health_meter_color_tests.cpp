#include "bhrv/health_meter_color.hpp"

#include <cassert>
#include <cmath>

using namespace bhrv;

int main()
{
    const Rgba8 health{ 1, 2, 3, 255 };
    const Rgba8 greenDark{ 4, 5, 6, 255 };
    const Rgba8 damage{ 7, 8, 9, 255 };
    const Rgba8 redDark{ 10, 11, 12, 255 };
    const Rgba8 armor{ 13, 14, 15, 255 };
    const Rgba8 blueDark{ 16, 17, 18, 255 };

    const auto normal = SelectHealthMeterColors(0.251, health, greenDark, damage, redDark);
    assert(normal.fill.r == health.r);
    assert(normal.empty.r == greenDark.r);

    const auto boundary = SelectHealthMeterColors(0.25, health, greenDark, damage, redDark);
    assert(boundary.fill.r == damage.r);
    assert(boundary.empty.r == redDark.r);

    const auto critical = SelectHealthMeterColors(0.01, health, greenDark, damage, redDark);
    assert(critical.fill.r == damage.r);
    assert(critical.empty.r == redDark.r);

    const auto armorColors = SelectArmorMeterColors(armor, blueDark);
    assert(armorColors.fill.r == armor.r);
    assert(armorColors.empty.r == blueDark.r);

    assert(NormalizeHealth(50.0, 100.0) == 0.5);
    assert(NormalizeArmor(25.0, 100.0) == 0.25);
    assert(NormalizeMeter(150.0, 100.0) == 1.0);
    assert(NormalizeMeter(-1.0, 100.0) == 0.0);
    assert(NormalizeMeter(50.0, 0.0) == 0.0);
    assert(NormalizeMeter(std::nan(""), 100.0) == 0.0);

    return 0;
}
