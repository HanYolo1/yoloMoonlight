#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <vector>

class QDateTime;
class QImage;
class QString;

// One picture of the stream, as the renderer drew it, without any overlays.
struct Screenshot {
    int width = 0;
    int height = 0;
    // 10 bits per color with red in the lowest bits, otherwise 8 bits with red in the lowest byte
    bool tenBit = false;
    // HDR10: BT.2020 primaries with the PQ curve. Otherwise sRGB.
    bool hdr = false;
    std::vector<uint32_t> pixels;

    bool isValid() const
    {
        return width > 0 && height > 0 && pixels.size() == size_t(width) * size_t(height);
    }
};

// Gets an invalid picture if none could be taken. Called on a worker thread.
using ScreenshotCallback = std::function<void(Screenshot)>;

namespace Screenshots {

// Where screenshots go: "Moonlight" in the user's pictures folder
QString folder();

// What a normal display shows. HDR highlights are compressed into its range.
QImage toSdr(const Screenshot& picture);

// Linear half-float RGBA in which 1.0 is 80 nits, the format of Windows HDR pictures
std::vector<uint16_t> toScRgb(const Screenshot& picture);

// Writes a PNG file and, for HDR on Windows, a JPEG XR file next to it that keeps
// the full range. Takes a while, so call it on a worker thread.
bool save(const Screenshot& picture, const QString& folder, const QString& game, const QDateTime& time);

}
