#ifndef NOMINMAX
#define NOMINMAX
#endif

#include "screenshot.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QImage>
#include <QImageWriter>
#include <QStandardPaths>
#include <qfloat16.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>

#include "SDL_compat.h"

#ifdef Q_OS_WIN32
#include <objbase.h>
#include <wincodec.h>
#include <wrl/client.h>
#endif

namespace {

// The brightness of white in SDR content that is shown in HDR (ITU-R BT.2408)
constexpr double SDR_WHITE_NITS = 203;
constexpr double SCRGB_WHITE_NITS = 80;

double pqToNits(double value)
{
    const double p = std::pow(value, 1 / 78.84375);
    return 10000 * std::pow(std::max(p - 0.8359375, 0.0) / (18.8515625 - 18.6875 * p), 1 / 0.1593017578125);
}

double nitsToPq(double nits)
{
    const double p = std::pow(nits / 10000, 0.1593017578125);
    return std::pow((0.8359375 + 18.8515625 * p) / (1 + 18.6875 * p), 78.84375);
}

double linearToSrgb(double value)
{
    return value <= 0.0031308 ? value * 12.92 : 1.055 * std::pow(value, 1 / 2.4) - 0.055;
}

// The tone curve of ITU-R BT.2390 for a display that ends at SDR white. It leaves
// dark and middle tones alone. Both values are PQ encoded.
double toneMap(double value, double peak)
{
    const double white = nitsToPq(SDR_WHITE_NITS);
    if (peak <= white) {
        return value;
    }
    const double limit = white / peak;
    const double knee = 1.5 * limit - 0.5;
    const double x = std::min(value / peak, 1.0);
    if (x < knee) {
        return value;
    }
    const double t = (x - knee) / (1 - knee), t2 = t * t, t3 = t2 * t;
    return peak * ((2 * t3 - 3 * t2 + 1) * knee + (t3 - 2 * t2 + t) * (1 - knee) + (3 * t2 - 2 * t3) * limit);
}

using CodeTable = std::array<float, 1024>;

const CodeTable& nitsByCode()
{
    static const CodeTable table = [] {
        CodeTable nits;
        for (int code = 0; code < 1024; ++code) {
            nits[size_t(code)] = float(pqToNits(code / 1023.0));
        }
        return nits;
    }();
    return table;
}

struct Color {
    float r, g, b;
};

inline Color bt2020ToBt709(float r, float g, float b)
{
    return { 1.660491f * r - 0.587641f * g - 0.072850f * b,
             -0.124550f * r + 1.132900f * g - 0.008349f * b,
             -0.018151f * r - 0.100579f * g + 1.118730f * b };
}

inline uint32_t red(uint32_t pixel) { return pixel & 0x3FF; }
inline uint32_t green(uint32_t pixel) { return (pixel >> 10) & 0x3FF; }
inline uint32_t blue(uint32_t pixel) { return (pixel >> 20) & 0x3FF; }
inline uint32_t brightest(uint32_t pixel) { return std::max({ red(pixel), green(pixel), blue(pixel) }); }

// The brightest color value in the picture, except for a few stray pixels
int peakCode(const Screenshot& picture)
{
    std::array<size_t, 1024> histogram{};
    for (uint32_t pixel : picture.pixels) {
        ++histogram[brightest(pixel)];
    }
    size_t above = 0;
    int code = 1023;
    while (code > 0 && (above += histogram[size_t(code)]) <= picture.pixels.size() / 10000) {
        --code;
    }
    return code;
}

QString fileName(QString game, const QDateTime& time)
{
    for (QChar& c : game) {
        if (c < QChar(' ') || QString("<>:\"/\\|?*").contains(c)) {
            c = ' ';
        }
    }
    game = game.simplified().left(80).trimmed();
    if (game.isEmpty() || game.startsWith('.')) {
        game.prepend("Moonlight");
    }
    return game + time.toString(" yyyy-MM-dd HH-mm-ss");
}

#ifdef Q_OS_WIN32
bool saveJpegXr(const Screenshot& picture, const QString& path)
{
    using Microsoft::WRL::ComPtr;

    std::vector<uint16_t> pixels = Screenshots::toScRgb(picture);
    const UINT width = UINT(picture.width), height = UINT(picture.height), stride = width * 8;
    const std::wstring nativePath = QDir::toNativeSeparators(path).toStdWString();

    const HRESULT initialized = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    HRESULT hr;
    {
        ComPtr<IWICImagingFactory> factory;
        ComPtr<IWICStream> stream;
        ComPtr<IWICBitmapEncoder> encoder;
        ComPtr<IWICBitmapFrameEncode> frame;
        ComPtr<IPropertyBag2> options;
        WICPixelFormatGUID format = GUID_WICPixelFormat64bppRGBAHalf;

        hr = CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&factory));
        if (SUCCEEDED(hr)) hr = factory->CreateStream(&stream);
        if (SUCCEEDED(hr)) hr = stream->InitializeFromFilename(nativePath.c_str(), GENERIC_WRITE);
        if (SUCCEEDED(hr)) hr = factory->CreateEncoder(GUID_ContainerFormatWmp, nullptr, &encoder);
        if (SUCCEEDED(hr)) hr = encoder->Initialize(stream.Get(), WICBitmapEncoderNoCache);
        if (SUCCEEDED(hr)) hr = encoder->CreateNewFrame(&frame, &options);
        if (SUCCEEDED(hr)) {
            wchar_t name[] = L"ImageQuality";
            PROPBAG2 option = {};
            option.pstrName = name;
            VARIANT quality = {};
            quality.vt = VT_R4;
            quality.fltVal = 0.95f;
            hr = options->Write(1, &option, &quality);
        }
        if (SUCCEEDED(hr)) hr = frame->Initialize(options.Get());
        if (SUCCEEDED(hr)) hr = frame->SetSize(width, height);
        if (SUCCEEDED(hr)) hr = frame->SetPixelFormat(&format);
        if (SUCCEEDED(hr) && !IsEqualGUID(format, GUID_WICPixelFormat64bppRGBAHalf)) hr = E_FAIL;
        if (SUCCEEDED(hr)) hr = frame->WritePixels(height, stride, stride * height, reinterpret_cast<BYTE*>(pixels.data()));
        if (SUCCEEDED(hr)) hr = frame->Commit();
        if (SUCCEEDED(hr)) hr = encoder->Commit();
    }
    if (SUCCEEDED(initialized)) {
        CoUninitialize();
    }

    if (FAILED(hr)) {
        SDL_LogError(SDL_LOG_CATEGORY_APPLICATION, "Saving the HDR screenshot failed: %x", unsigned(hr));
        QFile::remove(path);
        return false;
    }
    return true;
}
#endif

}

QString Screenshots::folder()
{
    return QDir(QStandardPaths::writableLocation(QStandardPaths::PicturesLocation)).filePath("Moonlight");
}

QImage Screenshots::toSdr(const Screenshot& picture)
{
    if (!picture.isValid()) {
        return {};
    }
    QImage image(picture.width, picture.height, QImage::Format_RGB32);
    if (image.isNull()) {
        return {};
    }

    // Everything that needs pow() is looked up, so that this stays fast at 4K
    CodeTable scale{};
    std::vector<uint8_t> encode;
    const CodeTable& nits = nitsByCode();
    constexpr int encodeSteps = 16384;
    if (picture.hdr) {
        const double peak = peakCode(picture) / 1023.0;
        for (int code = 1; code < 1024; ++code) {
            const double mapped = pqToNits(toneMap(code / 1023.0, peak));
            scale[size_t(code)] = float(mapped / std::max(double(nits[size_t(code)]), 1e-9) / SDR_WHITE_NITS);
        }
        encode.resize(encodeSteps + 1);
        for (int i = 0; i <= encodeSteps; ++i) {
            encode[size_t(i)] = uint8_t(std::lround(linearToSrgb(double(i) / encodeSteps) * 255));
        }
    }
    const auto encoded = [&](float value) {
        return encode[size_t(std::min(std::max(value, 0.0f), 1.0f) * encodeSteps + 0.5f)];
    };

    for (int y = 0; y < picture.height; ++y) {
        const uint32_t* in = picture.pixels.data() + size_t(y) * size_t(picture.width);
        QRgb* out = reinterpret_cast<QRgb*>(image.scanLine(y));
        for (int x = 0; x < picture.width; ++x) {
            const uint32_t pixel = in[x];
            if (picture.hdr) {
                // One factor for all three colors keeps the hue
                const float factor = scale[brightest(pixel)];
                const Color color = bt2020ToBt709(nits[red(pixel)] * factor, nits[green(pixel)] * factor,
                                                  nits[blue(pixel)] * factor);
                out[x] = qRgb(encoded(color.r), encoded(color.g), encoded(color.b));
            }
            else if (picture.tenBit) {
                const auto eightBit = [](uint32_t code) { return int((code * 255 + 511) / 1023); };
                out[x] = qRgb(eightBit(red(pixel)), eightBit(green(pixel)), eightBit(blue(pixel)));
            }
            else {
                out[x] = qRgb(int(pixel & 0xFF), int((pixel >> 8) & 0xFF), int((pixel >> 16) & 0xFF));
            }
        }
    }
    return image;
}

std::vector<uint16_t> Screenshots::toScRgb(const Screenshot& picture)
{
    static_assert(sizeof(qfloat16) == sizeof(uint16_t), "qfloat16 is a half float");
    if (!picture.isValid() || !picture.hdr) {
        return {};
    }

    const CodeTable& nits = nitsByCode();
    const size_t width = size_t(picture.width);
    std::vector<uint16_t> result(picture.pixels.size() * 4);
    std::vector<float> row(width * 4);
    for (size_t y = 0; y < size_t(picture.height); ++y) {
        const uint32_t* in = picture.pixels.data() + y * width;
        for (size_t x = 0; x < width; ++x) {
            const Color color = bt2020ToBt709(nits[red(in[x])], nits[green(in[x])], nits[blue(in[x])]);
            row[x * 4] = color.r / float(SCRGB_WHITE_NITS);
            row[x * 4 + 1] = color.g / float(SCRGB_WHITE_NITS);
            row[x * 4 + 2] = color.b / float(SCRGB_WHITE_NITS);
            row[x * 4 + 3] = 1;
        }
        // Uses the CPU's conversion instructions if it has them
        qFloatToFloat16(reinterpret_cast<qfloat16*>(result.data() + y * width * 4), row.data(), qsizetype(row.size()));
    }
    return result;
}

bool Screenshots::save(const Screenshot& picture, const QString& folder, const QString& game, const QDateTime& time)
{
    if (!picture.isValid()) {
        return false;
    }
    if (!QDir().mkpath(folder)) {
        SDL_LogError(SDL_LOG_CATEGORY_APPLICATION, "Creating the screenshot folder failed: %s", qPrintable(folder));
        return false;
    }

    // Never replace an earlier screenshot
    const QString base = QDir(folder).filePath(fileName(game, time));
    QString path = base;
    for (int i = 2; QFile::exists(path + ".png") || QFile::exists(path + ".jxr"); ++i) {
        path = QString("%1 (%2)").arg(base).arg(i);
    }

    QImageWriter writer(path + ".png", "png");
    // A slightly larger file in much less time
    writer.setQuality(80);
    bool saved = writer.write(toSdr(picture));
    if (!saved) {
        SDL_LogError(SDL_LOG_CATEGORY_APPLICATION, "Saving the screenshot failed: %s", qPrintable(writer.errorString()));
        QFile::remove(path + ".png");
    }
#ifdef Q_OS_WIN32
    if (picture.hdr) {
        saved = saveJpegXr(picture, path + ".jxr") && saved;
    }
#endif
    return saved;
}
