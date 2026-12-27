#ifndef NOMINMAX
#define NOMINMAX
#endif

#include "assertions.h"
#include "streaming/video/screenshot.h"

#include <QDateTime>
#include <QDir>
#include <QImage>
#include <QTemporaryDir>
#include <qfloat16.h>

#include <chrono>
#include <cmath>
#include <iostream>

#ifdef Q_OS_WIN32
#include "streaming/video/ffmpeg-renderers/d3d11screenshot.h"
#include <objbase.h>
#include <wincodec.h>
using Microsoft::WRL::ComPtr;
#endif

static uint32_t rgb10(int r, int g, int b) { return uint32_t(r) | uint32_t(g) << 10 | uint32_t(b) << 20 | 3u << 30; }

static int pqCode(double nits)
{
    const double p = std::pow(nits / 10000, 0.1593017578125);
    return int(std::lround(std::pow((0.8359375 + 18.8515625 * p) / (1 + 18.6875 * p), 78.84375) * 1023));
}

static Screenshot row(bool tenBit, bool hdr, std::vector<uint32_t> pixels)
{
    Screenshot picture;
    picture.width = int(pixels.size());
    picture.height = 1;
    picture.tenBit = tenBit;
    picture.hdr = hdr;
    picture.pixels = std::move(pixels);
    return picture;
}

static int grayAt(const QImage& image, int x)
{
    const QRgb pixel = image.pixel(x, 0);
    assert(std::abs(qRed(pixel) - qGreen(pixel)) <= 1 && std::abs(qRed(pixel) - qBlue(pixel)) <= 1);
    return qGreen(pixel);
}

static void testSdr()
{
    QImage image = Screenshots::toSdr(row(false, false, {0xFF030201, 0x00FFFFFF}));
    assert(image.pixel(0, 0) == qRgb(1, 2, 3) && image.pixel(1, 0) == qRgb(255, 255, 255));
    image = Screenshots::toSdr(row(true, false, {rgb10(1023, 512, 0), rgb10(0, 4, 1023)}));
    assert(image.pixel(0, 0) == qRgb(255, 128, 0) && image.pixel(1, 0) == qRgb(0, 1, 255));
    assert(Screenshots::toSdr({}).isNull() && Screenshots::toScRgb({}).empty());
}

static void testHdr()
{
    // Nothing brighter than SDR white: an exact conversion
    const auto gray = [](double nits) { return rgb10(pqCode(nits), pqCode(nits), pqCode(nits)); };
    QImage image = Screenshots::toSdr(row(true, true, {gray(0), gray(203 * 0.2140), gray(203)}));
    assert(grayAt(image, 0) == 0 && std::abs(grayAt(image, 1) - 128) <= 1 && grayAt(image, 2) >= 254);

    // Highlights keep their order, and the darker tones stay the same
    image = Screenshots::toSdr(row(true, true, {gray(203 * 0.2140), gray(203), gray(400), gray(1000)}));
    std::cout << "HDR grays: " << grayAt(image, 0) << " " << grayAt(image, 1) << " " << grayAt(image, 2) << " "
              << grayAt(image, 3) << "\n";
    assert(std::abs(grayAt(image, 0) - 128) <= 1 && grayAt(image, 1) > 215 && grayAt(image, 1) < grayAt(image, 2));
    assert(grayAt(image, 2) < grayAt(image, 3) && grayAt(image, 3) >= 254);

    // Red as wide as BT.2020 allows
    image = Screenshots::toSdr(row(true, true, {rgb10(pqCode(203), 0, 0)}));
    assert(image.pixel(0, 0) == qRgb(255, 0, 0));

    const auto pixels = Screenshots::toScRgb(row(true, true, {gray(80), gray(1000), rgb10(pqCode(80), 0, 0)}));
    const auto value = [&](size_t i) { return float(reinterpret_cast<const qfloat16*>(pixels.data())[i]); };
    assert(pixels.size() == 12 && std::abs(value(0) - 1) < 0.02f && std::abs(value(1) - 1) < 0.02f && value(3) == 1);
    assert(std::abs(value(5) - 12.5f) < 0.2f);
    assert(value(8) > 1.6f && value(9) < -0.1f); // Colors outside BT.709 are kept
}

static Screenshot largePicture()
{
    Screenshot picture;
    picture.width = 3840;
    picture.height = 2160;
    picture.tenBit = picture.hdr = true;
    picture.pixels.resize(3840 * 2160);
    uint32_t noise = 1;
    for (size_t i = 0; i < picture.pixels.size(); ++i) {
        noise = noise * 1664525 + 1013904223;
        const int x = int(i % 3840), y = int(i / 3840), grain = int(noise >> 29);
        picture.pixels[i] = rgb10(x * 700 / 3840 + grain, y * 700 / 2160 + grain, (x + y) * 700 / 6000 + grain);
    }
    return picture;
}

static void testSaving()
{
    QTemporaryDir temporary;
    const QString folder = temporary.path() + "/new/Moonlight";
    const QDateTime time(QDate(2026, 12, 27), QTime(9, 8, 7));
    const Screenshot small = row(false, false, {0xFF030201, 0x00FFFFFF});
    assert(Screenshots::save(small, folder, "Tom Clancy's: \"A/B\"?", time));
    assert(Screenshots::save(small, folder, "Tom Clancy's: \"A/B\"?", time));
    assert(Screenshots::save(small, folder, "...", time) && Screenshots::save(small, folder, "", time));
    assert(!Screenshots::save({}, folder, "x", time));
    const QStringList files = QDir(folder).entryList(QDir::Files, QDir::Name);
    std::cout << qPrintable(files.join("\n")) << "\n";
    assert(files.size() == 4 && files.contains("Tom Clancy's A B 2026-12-27 09-08-07.png"));
    assert(files.contains("Tom Clancy's A B 2026-12-27 09-08-07 (2).png"));
    assert(QImage(folder + "/Tom Clancy's A B 2026-12-27 09-08-07.png").pixel(0, 0) == qRgb(1, 2, 3));

    const Screenshot large = largePicture();
    const auto started = std::chrono::steady_clock::now();
    assert(Screenshots::save(large, folder, "4K", time));
    std::cout << "4K HDR save: " << std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - started).count() << " ms\n";
    const QString path = folder + "/4K 2026-12-27 09-08-07";
    assert(QImage(path + ".png").size() == QSize(3840, 2160));

#ifdef Q_OS_WIN32
    // Windows has to read the HDR file back with its full range
    assert(SUCCEEDED(CoInitializeEx(nullptr, COINIT_MULTITHREADED)));
    {
        ComPtr<IWICImagingFactory> factory;
        ComPtr<IWICBitmapDecoder> decoder;
        ComPtr<IWICBitmapFrameDecode> frame;
        const std::wstring file = QDir::toNativeSeparators(path + ".jxr").toStdWString();
        assert(SUCCEEDED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&factory))));
        assert(SUCCEEDED(factory->CreateDecoderFromFilename(file.c_str(), nullptr, GENERIC_READ, WICDecodeMetadataCacheOnDemand, &decoder)));
        assert(SUCCEEDED(decoder->GetFrame(0, &frame)));
        WICPixelFormatGUID format;
        UINT width = 0, height = 0;
        assert(SUCCEEDED(frame->GetPixelFormat(&format)) && IsEqualGUID(format, GUID_WICPixelFormat64bppRGBAHalf));
        assert(SUCCEEDED(frame->GetSize(&width, &height)) && width == 3840 && height == 2160);
        const auto expected = Screenshots::toScRgb(large);
        std::vector<uint16_t> line(3840 * 4);
        const WICRect rect{0, 2000, 3840, 1};
        assert(SUCCEEDED(frame->CopyPixels(&rect, 3840 * 8, 3840 * 8, reinterpret_cast<BYTE*>(line.data()))));
        const auto value = [](uint16_t bits) { qfloat16 f; memcpy(&f, &bits, sizeof(f)); return float(f); };
        double error = 0, total = 0;
        for (size_t i = 0; i < line.size(); ++i) {
            const float wanted = value(expected[size_t(2000) * 3840 * 4 + i]);
            error += std::abs(value(line[i]) - wanted);
            total += std::abs(wanted);
        }
        std::cout << "JPEG XR average error: " << 100 * error / total << "%\n";
        assert(error < 0.05 * total);
    }
    CoUninitialize();
#endif
}

#ifdef Q_OS_WIN32
static void testCapture()
{
    ComPtr<ID3D11Device> device;
    ComPtr<ID3D11DeviceContext> context;
    assert(SUCCEEDED(D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_WARP, nullptr, 0, nullptr, 0, D3D11_SDK_VERSION,
                                       &device, nullptr, &context)));
    D3D11_TEXTURE2D_DESC desc = {};
    desc.Width = 640;
    desc.Height = 480;
    desc.MipLevels = desc.ArraySize = desc.SampleDesc.Count = 1;
    desc.Format = DXGI_FORMAT_R10G10B10A2_UNORM;
    desc.BindFlags = D3D11_BIND_RENDER_TARGET;
    ComPtr<ID3D11Texture2D> target;
    ComPtr<ID3D11RenderTargetView> view;
    assert(SUCCEEDED(device->CreateTexture2D(&desc, nullptr, &target)));
    assert(SUCCEEDED(device->CreateRenderTargetView(target.Get(), nullptr, &view)));

    std::mutex contextLock;
    std::mutex resultLock;
    std::condition_variable finished;
    int results = 0;
    Screenshot last;
    const auto callback = [&](Screenshot picture) {
        std::lock_guard<std::mutex> guard(resultLock);
        last = std::move(picture);
        ++results;
        finished.notify_all();
    };
    const auto frame = [&](D3D11Screenshot& screenshot, float brightness) {
        std::lock_guard<std::mutex> guard(contextLock);
        const float color[] = {brightness, 0, 1, 1}, menu[] = {0, 1, 0, 1};
        context->ClearRenderTargetView(view.Get(), color);
        if (screenshot.wanted()) screenshot.copy(view.Get(), {0, 60, 640, 420}, true);
        context->ClearRenderTargetView(view.Get(), menu); // Drawn over the video
        screenshot.frameDone();
    };
    {
        D3D11Screenshot screenshot(device.Get(), context.Get(), [&](bool lock) { lock ? contextLock.lock() : contextLock.unlock(); });
        for (int shot = 1; shot <= 5; ++shot) {
            // The object can still be finishing the last one
            while (!screenshot.request(640, 480, desc.Format, callback)) std::this_thread::yield();
            assert(!screenshot.request(640, 480, desc.Format, callback));
            while (true) {
                {
                    std::lock_guard<std::mutex> guard(resultLock);
                    if (results == shot) break;
                }
                frame(screenshot, 1);
                std::this_thread::sleep_for(std::chrono::milliseconds(1));
            }
            assert(last.isValid() && last.width == 640 && last.height == 360 && last.tenBit && last.hdr);
            for (uint32_t pixel : last.pixels) assert(pixel == rgb10(1023, 0, 1023));
        }

        // The window has another size by now
        while (!screenshot.request(800, 600, desc.Format, callback)) std::this_thread::yield();
        while (!screenshot.wanted()) std::this_thread::yield();
        frame(screenshot, 1);
        std::unique_lock<std::mutex> guard(resultLock);
        assert(finished.wait_for(guard, std::chrono::seconds(5), [&] { return results == 6; }) && !last.isValid());
        guard.unlock();

        // Stops without a frame
        while (!screenshot.request(640, 480, desc.Format, callback)) std::this_thread::yield();
    }
    assert(results == 7 && !last.isValid());
}
#endif

int main()
{
    testSdr();
    testHdr();
    testSaving();
#ifdef Q_OS_WIN32
    testCapture();
#endif
    std::cout << "Screenshot tests passed\n";
    return 0;
}
