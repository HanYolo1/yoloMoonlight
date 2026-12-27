#pragma once

#include "streaming/video/streammenu.h"

#include <algorithm>
#include <atomic>
#include <deque>
#include <mutex>
#include <string>
#include <vector>

// Keeps the latest warnings and errors of the current stream for the in-stream
// menu. Any thread can log. Nothing else that is logged reaches this.
class SessionLog
{
public:
    static constexpr size_t Capacity = 50;
    static constexpr size_t MaxLength = 400;

    static SessionLog& get()
    {
        static SessionLog instance;
        return instance;
    }

    bool isActive() const { return m_Active.load(std::memory_order_relaxed); }

    void start()
    {
        std::lock_guard<std::mutex> lock(m_Lock);
        m_Problems.clear();
        m_Active = true;
    }

    void stop() { m_Active = false; }

    void add(bool error, std::string time, std::string text)
    {
        if (!isActive()) return;
        while (!text.empty() && (text.back() == '\n' || text.back() == '\r' || text.back() == ' ')) text.pop_back();
        if (text.empty()) return;
        if (text.size() > MaxLength) {
            size_t end = MaxLength;
            while (end > 0 && (text[end] & 0xC0) == 0x80) --end; // Keep whole UTF-8 characters
            text.resize(end);
        }
        std::lock_guard<std::mutex> lock(m_Lock);
        const auto same = std::find_if(m_Problems.begin(), m_Problems.end(), [&](const Overlay::Problem& problem) {
            return problem.error == error && problem.text == text;
        });
        unsigned count = 1;
        if (same != m_Problems.end()) {
            count = same->count + 1;
            m_Problems.erase(same);
        }
        else if (m_Problems.size() == Capacity) {
            m_Problems.pop_back();
        }
        m_Problems.push_front({std::move(time), std::move(text), error, count});
    }

    // Newest first
    std::vector<Overlay::Problem> copy()
    {
        std::lock_guard<std::mutex> lock(m_Lock);
        return {m_Problems.begin(), m_Problems.end()};
    }

private:
    std::mutex m_Lock;
    std::atomic<bool> m_Active{false};
    std::deque<Overlay::Problem> m_Problems;
};
