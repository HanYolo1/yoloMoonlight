#pragma once

#include "streaming/video/screenshot.h"

#include <d3d11_4.h>
#include <wrl/client.h>

#include <atomic>
#include <condition_variable>
#include <functional>
#include <mutex>
#include <thread>

// Copies a picture of the stream to the CPU without holding up the video.
// The render thread only queues one GPU copy into a texture that is already
// there. Creating the textures, reading the picture back and waiting for the GPU
// happen on a worker thread, which uses the context only after the frame was
// presented and only for calls that don't wait.
class D3D11Screenshot
{
public:
    // Locks or unlocks the immediate context
    using ContextLock = std::function<void(bool lock)>;

    D3D11Screenshot(ID3D11Device* device, ID3D11DeviceContext* context, ContextLock lockContext);
    ~D3D11Screenshot();

    // Takes the next picture that is rendered at this size. Returns false if
    // one is already being taken. Call it from one thread only.
    bool request(UINT width, UINT height, DXGI_FORMAT format, ScreenshotCallback callback);

    // On the render thread with the context locked:
    bool wanted() const { return m_State.load(std::memory_order_acquire) == State::Waiting; }
    void copy(ID3D11RenderTargetView* target, const RECT& video, bool hdr);
    // The frame was handed to the display, or dropped
    void frameDone()
    {
        if (m_State.load(std::memory_order_acquire) != State::Copied) {
            return;
        }
        {
            // The worker may have stopped waiting for this
            std::lock_guard<std::mutex> lock(m_Lock);
            State expected = State::Copied;
            m_State.compare_exchange_strong(expected, State::Presented);
        }
        m_Changed.notify_all();
    }

private:
    enum class State { Idle, Preparing, Waiting, Copying, Copied, Presented, Failed };

    void setState(State state);
    Screenshot take(UINT width, UINT height, DXGI_FORMAT format);

    Microsoft::WRL::ComPtr<ID3D11Device> m_Device;
    Microsoft::WRL::ComPtr<ID3D11DeviceContext> m_Context;
    ContextLock m_LockContext;

    std::atomic<State> m_State{State::Idle};
    std::atomic<bool> m_Stopping{false};
    std::mutex m_Lock;
    std::condition_variable m_Changed;
    std::thread m_Thread;

    // Set by the worker before Waiting and by the render thread before Copied
    Microsoft::WRL::ComPtr<ID3D11Texture2D> m_Texture;
    D3D11_TEXTURE2D_DESC m_Desc = {};
    UINT m_VideoWidth = 0, m_VideoHeight = 0;
    bool m_Hdr = false;
};
