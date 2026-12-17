#pragma once

// Static HDR10 metadata in the units DXGI_HDR_METADATA_HDR10 and the HDMI
// static metadata InfoFrame use. It has no Windows or FFmpeg dependency so the
// conversion can be tested on any platform.

#include <cmath>
#include <cstdint>

struct Hdr10Metadata
{
    // CIE 1931 xy chromaticity in units of 0.00002, red/green/blue order.
    uint16_t primaries[3][2] = {};
    uint16_t whitePoint[2] = {};
    // Whole nits.
    uint32_t maxMasteringLuminance = 0;
    // Units of 0.0001 nits.
    uint32_t minMasteringLuminance = 0;
    // Whole nits.
    uint16_t maxContentLightLevel = 0;
    uint16_t maxFrameAverageLightLevel = 0;

    // A host without metadata (GeForce Experience) sends all zeroes. Passing
    // that on would tell the display nothing, so callers leave the default.
    bool hasAnyValue() const
    {
        for (const auto& primary : primaries) {
            if (primary[0] || primary[1]) return true;
        }
        return whitePoint[0] || whitePoint[1] || maxMasteringLuminance ||
               minMasteringLuminance || maxContentLightLevel || maxFrameAverageLightLevel;
    }

    bool operator==(const Hdr10Metadata& other) const
    {
        for (int i = 0; i < 3; i++) {
            if (primaries[i][0] != other.primaries[i][0] ||
                    primaries[i][1] != other.primaries[i][1]) return false;
        }
        return whitePoint[0] == other.whitePoint[0] && whitePoint[1] == other.whitePoint[1] &&
               maxMasteringLuminance == other.maxMasteringLuminance &&
               minMasteringLuminance == other.minMasteringLuminance &&
               maxContentLightLevel == other.maxContentLightLevel &&
               maxFrameAverageLightLevel == other.maxFrameAverageLightLevel;
    }

    bool operator!=(const Hdr10Metadata& other) const { return !(*this == other); }

    // Converts a chromaticity coordinate (0..1) to units of 0.00002.
    static uint16_t chromaticity(double xy)
    {
        if (!(xy > 0)) return 0;
        if (xy >= 1) return 50000;
        return static_cast<uint16_t>(std::lround(xy * 50000.0));
    }

    // Converts a luminance in nits to whole nits, saturating at the limit.
    static uint32_t nits(double value, uint32_t limit)
    {
        if (!(value > 0)) return 0;
        if (value >= limit) return limit;
        return static_cast<uint32_t>(std::lround(value));
    }

    // Converts a luminance in nits to units of 0.0001 nits (at most 6.5535 nits,
    // the HDMI field's range).
    static uint32_t tenThousandthNits(double value)
    {
        if (!(value > 0)) return 0;
        if (value >= 6.5535) return 65535;
        return static_cast<uint32_t>(std::lround(value * 10000.0));
    }
};
