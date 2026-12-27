#ifndef NOMINMAX
#define NOMINMAX
#endif

#include "d3d11screenshot.h"

#include "SDL_compat.h"

#include <algorithm>
#include <chrono>
#include <cstring>

using Microsoft::WRL::ComPtr;
using namespace std::chrono_literals;

D3D11Screenshot::D3D11Screenshot(ID3D11Device* device, ID3D11DeviceContext* context, ContextLock lockContext)
    : m_Device(device), m_Context(context), m_LockContext(std::move(lockContext))
{
}

D3D11Screenshot::~D3D11Screenshot()
{
    {
        std::lock_guard<std::mutex> lock(m_Lock);
        m_Stopping = true;
    }
    m_Changed.notify_all();
    if (m_Thread.joinable()) {
        m_Thread.join();
    }
}

void D3D11Screenshot::setState(State state)
{
    {
        std::lock_guard<std::mutex> lock(m_Lock);
        m_State.store(state, std::memory_order_release);
    }
    m_Changed.notify_all();
}

bool D3D11Screenshot::request(UINT width, UINT height, DXGI_FORMAT format, ScreenshotCallback callback)
{
    if (m_State != State::Idle) {
        return false;
    }
    if (m_Thread.joinable()) {
        m_Thread.join(); // It has already finished with this object
    }
    m_State = State::Preparing;
    m_Thread = std::thread([this, width, height, format, callback = std::move(callback)] {
        Screenshot picture = take(width, height, format);
        m_Texture.Reset();
        // The callback only hands the picture over, so it can't hold up the next one for long
        callback(std::move(picture));
        setState(State::Idle);
    });
    return true;
}

void D3D11Screenshot::copy(ID3D11RenderTargetView* target, const RECT& video, bool hdr)
{
    State expected = State::Waiting;
    if (!m_State.compare_exchange_strong(expected, State::Copying)) {
        return;
    }

    ComPtr<ID3D11Resource> resource;
    ComPtr<ID3D11Texture2D> picture;
    target->GetResource(&resource);
    D3D11_TEXTURE2D_DESC desc = {};
    if (SUCCEEDED(resource.As(&picture))) {
        picture->GetDesc(&desc);
    }

    // Without the black bars around the video
    D3D11_BOX box = {};
    box.left = UINT(std::max<LONG>(video.left, 0));
    box.top = UINT(std::max<LONG>(video.top, 0));
    box.right = std::min(UINT(std::max<LONG>(video.right, 0)), desc.Width);
    box.bottom = std::min(UINT(std::max<LONG>(video.bottom, 0)), desc.Height);
    box.back = 1;
    if (desc.Width != m_Desc.Width || desc.Height != m_Desc.Height || desc.Format != m_Desc.Format ||
            box.left >= box.right || box.top >= box.bottom) {
        // The window changed in the meantime
        setState(State::Failed);
        return;
    }

    m_Context->CopySubresourceRegion(m_Texture.Get(), 0, 0, 0, 0, picture.Get(), 0, &box);
    m_VideoWidth = box.right - box.left;
    m_VideoHeight = box.bottom - box.top;
    m_Hdr = hdr;
    setState(State::Copied);
}

Screenshot D3D11Screenshot::take(UINT width, UINT height, DXGI_FORMAT format)
{
    m_Desc = {};
    m_Desc.Width = width;
    m_Desc.Height = height;
    m_Desc.MipLevels = 1;
    m_Desc.ArraySize = 1;
    m_Desc.Format = format;
    m_Desc.SampleDesc.Count = 1;
    m_Desc.Usage = D3D11_USAGE_DEFAULT;

    D3D11_TEXTURE2D_DESC readableDesc = m_Desc;
    readableDesc.Usage = D3D11_USAGE_STAGING;
    readableDesc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;

    ComPtr<ID3D11Texture2D> readable;
    HRESULT hr = m_Device->CreateTexture2D(&m_Desc, nullptr, &m_Texture);
    if (SUCCEEDED(hr)) {
        hr = m_Device->CreateTexture2D(&readableDesc, nullptr, &readable);
    }
    if (FAILED(hr)) {
        SDL_LogError(SDL_LOG_CATEGORY_APPLICATION, "Creating the screenshot textures failed: %x", unsigned(hr));
        return {};
    }
    setState(State::Waiting);

    {
        std::unique_lock<std::mutex> lock(m_Lock);
        const auto copied = [this] {
            const State state = m_State;
            return state == State::Copied || state == State::Presented || state == State::Failed;
        };
        m_Changed.wait_for(lock, 3s, [&] { return m_Stopping || copied(); });
        State expected = State::Waiting;
        if (m_State.compare_exchange_strong(expected, State::Failed)) {
            if (!m_Stopping) {
                SDL_LogWarn(SDL_LOG_CATEGORY_APPLICATION, "No frame arrived for the screenshot");
            }
            return {};
        }
        // The render thread may be in the middle of the copy
        m_Changed.wait(lock, copied);
        if (m_State == State::Failed) {
            SDL_LogWarn(SDL_LOG_CATEGORY_APPLICATION, "The window changed while taking the screenshot");
            return {};
        }
        // Reading the picture back must not delay this frame
        m_Changed.wait_for(lock, 100ms, [this] { return m_Stopping || m_State == State::Presented; });
    }

    m_LockContext(true);
    m_Context->CopyResource(readable.Get(), m_Texture.Get());
    m_Context->Flush();
    m_LockContext(false);

    D3D11_MAPPED_SUBRESOURCE mapped = {};
    const auto deadline = std::chrono::steady_clock::now() + 2s;
    do {
        std::this_thread::sleep_for(4ms);
        m_LockContext(true);
        hr = m_Context->Map(readable.Get(), 0, D3D11_MAP_READ, D3D11_MAP_FLAG_DO_NOT_WAIT, &mapped);
        m_LockContext(false);
    } while (hr == DXGI_ERROR_WAS_STILL_DRAWING && std::chrono::steady_clock::now() < deadline);
    if (FAILED(hr)) {
        SDL_LogError(SDL_LOG_CATEGORY_APPLICATION, "Reading the screenshot failed: %x", unsigned(hr));
        return {};
    }

    Screenshot picture;
    picture.width = int(m_VideoWidth);
    picture.height = int(m_VideoHeight);
    picture.tenBit = format == DXGI_FORMAT_R10G10B10A2_UNORM;
    picture.hdr = m_Hdr && picture.tenBit;
    picture.pixels.resize(size_t(m_VideoWidth) * m_VideoHeight);
    for (UINT y = 0; y < m_VideoHeight; ++y) {
        std::memcpy(picture.pixels.data() + size_t(y) * m_VideoWidth,
                    static_cast<const uint8_t*>(mapped.pData) + size_t(y) * mapped.RowPitch, size_t(m_VideoWidth) * 4);
    }

    m_LockContext(true);
    m_Context->Unmap(readable.Get(), 0);
    m_LockContext(false);
    return picture;
}
