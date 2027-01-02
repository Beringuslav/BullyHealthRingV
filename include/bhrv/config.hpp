#pragma once

#include "bhrv/ped_ring_visuals.hpp"
#include "bhrv/ped_selection.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdlib>
#include <string>
#include <string_view>

namespace bhrv
{
    struct ModConfig
    {
        PedSelectionSettings pedSelection{};
        PedRingSettings rings{};

        bool tintByHealth{ true };
        bool enableWaveEffect{ true };
        bool skipPedsInVehicles{ true };
        double ringRadius{ 0.7 };
        double maxDistance{ 25.0 };
        double maxHeightDiff{ 6.0 };
        double footOffset{ 0.95 };
        double groundLift{ 0.04 };
    };

    namespace config_detail
    {
        inline std::string Trim(std::string_view value)
        {
            std::size_t first = 0;
            while (first < value.size() &&
                   std::isspace(static_cast<unsigned char>(value[first])))
                ++first;

            std::size_t last = value.size();
            while (last > first &&
                   std::isspace(static_cast<unsigned char>(value[last - 1])))
                --last;

            return std::string(value.substr(first, last - first));
        }

        inline std::string Lower(std::string value)
        {
            std::transform(value.begin(), value.end(), value.begin(),
                [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
            return value;
        }

        inline bool ParseBool(std::string_view value, bool fallback)
        {
            const auto v = Lower(Trim(value));
            if (v == "1" || v == "true" || v == "yes" || v == "on")
                return true;
            if (v == "0" || v == "false" || v == "no" || v == "off")
                return false;
            return fallback;
        }

        inline double ParseNumber(
            std::string_view value, double fallback, double minimum, double maximum)
        {
            const std::string text = Trim(value);
            if (text.empty())
                return fallback;

            char* end = nullptr;
            const double parsed = std::strtod(text.c_str(), &end);
            if (end == text.c_str() || *end != '\0' || !std::isfinite(parsed))
                return fallback;

            return std::clamp(parsed, minimum, maximum);
        }

        inline unsigned int ParseUnsigned(
            std::string_view value, unsigned int fallback,
            unsigned int minimum, unsigned int maximum)
        {
            const double parsed = ParseNumber(
                value, static_cast<double>(fallback),
                static_cast<double>(minimum), static_cast<double>(maximum));
            return static_cast<unsigned int>(parsed);
        }
    }

    // Parses the project's INI section without depending on Win32 profile APIs.
    // Unknown keys and unrelated sections are ignored; malformed values keep
    // their documented defaults, and numeric settings are clamped safely.
    inline ModConfig ParseConfig(std::string_view iniText)
    {
        ModConfig config{};
        bool inSection = false;
        std::size_t offset = 0;

        while (offset <= iniText.size())
        {
            const std::size_t end = iniText.find_first_of("\r\n", offset);
            const std::size_t length = (end == std::string_view::npos)
                ? iniText.size() - offset : end - offset;
            const std::string line = config_detail::Trim(iniText.substr(offset, length));

            if (!line.empty() && line[0] != ';' && line[0] != '#')
            {
                if (line.front() == '[' && line.back() == ']')
                {
                    inSection = config_detail::Lower(
                        config_detail::Trim(std::string_view(line).substr(1, line.size() - 2)))
                        == "bullyhealthringv";
                }
                else if (inSection)
                {
                    const auto equals = line.find('=');
                    if (equals != std::string::npos)
                    {
                        const std::string key = config_detail::Lower(
                            config_detail::Trim(std::string_view(line).substr(0, equals)));
                        const std::string_view value =
                            std::string_view(line).substr(equals + 1);

                        if (key == "showtargetedped")
                            config.pedSelection.showTargetedPed =
                                config_detail::ParseBool(value, config.pedSelection.showTargetedPed);
                        else if (key == "shownearbypeds")
                            config.pedSelection.showNearbyPeds =
                                config_detail::ParseBool(value, config.pedSelection.showNearbyPeds);
                        else if (key == "showattackingpeds")
                            config.pedSelection.showAttackingPeds =
                                config_detail::ParseBool(value, config.pedSelection.showAttackingPeds);
                        else if (key == "tintbyhealth")
                            config.tintByHealth = config_detail::ParseBool(value, config.tintByHealth);
                        else if (key == "enablewaveeffect")
                            config.enableWaveEffect =
                                config_detail::ParseBool(value, config.enableWaveEffect);
                        else if (key == "skippedsinvehicles")
                            config.skipPedsInVehicles =
                                config_detail::ParseBool(value, config.skipPedsInVehicles);
                        else if (key == "ringradius")
                            config.ringRadius = config_detail::ParseNumber(value, 0.7, 0.2, 5.0);
                        else if (key == "maxdistance")
                            config.maxDistance = config_detail::ParseNumber(value, 25.0, 1.0, 200.0);
                        else if (key == "maxheightdiff")
                            config.maxHeightDiff = config_detail::ParseNumber(value, 6.0, 0.5, 100.0);
                        else if (key == "footoffset")
                            config.footOffset = config_detail::ParseNumber(value, 0.95, 0.0, 3.0);
                        else if (key == "groundlift")
                            config.groundLift = config_detail::ParseNumber(value, 0.04, 0.0, 1.0);
                        else if (key == "showarmorring")
                            config.rings.showArmorRing =
                                config_detail::ParseBool(value, config.rings.showArmorRing);
                        else if (key == "armorringradiusscale")
                        {
                            const double parsedScale =
                                config_detail::ParseNumber(value, 0.70, 0.1, 0.95);
                            // 0.62 and 0.82 were earlier package defaults.
                            // Upgrade either untouched value to the measured
                            // edge-to-edge scale of the original ring artwork.
                            const bool legacyDefault =
                                std::abs(parsedScale - 0.62) < 1.0e-9 ||
                                std::abs(parsedScale - 0.82) < 1.0e-9;
                            config.rings.innerArmorRadiusScale =
                                legacyDefault ? 0.70 : parsedScale;
                        }
                    }
                }
            }

            if (end == std::string_view::npos)
                break;
            offset = end + 1;
            if (offset < iniText.size() && iniText[end] == '\r' && iniText[offset] == '\n')
                ++offset;
        }

        config.rings.outerHealthRadius = config.ringRadius;
        return config;
    }
}
