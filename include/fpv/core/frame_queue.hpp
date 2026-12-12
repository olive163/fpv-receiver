// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "fpv/core/types.hpp"

#include <condition_variable>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <mutex>

namespace fpv {

/// Bounded frame queue between the capture thread and the render thread.
/// Low latency is more important than completeness: when full, the OLDEST frame
/// is dropped (never block the producer). This is the "zero-buffering" behaviour
/// required for FPV. SetCapacity() is safe to call while running.
class FrameQueue {
public:
    explicit FrameQueue(std::size_t capacity = 2);

    void Push(Frame&& frame);
    [[nodiscard]] bool Pop(Frame& out, int timeoutMs = 16);
    void Clear();

    [[nodiscard]] std::size_t Size() const;
    [[nodiscard]] std::size_t Capacity() const;
    [[nodiscard]] std::uint64_t Dropped() const;
    void SetCapacity(std::size_t capacity);

private:
    mutable std::mutex mutex_;
    std::condition_variable cv_;
    std::deque<Frame> queue_;
    std::size_t capacity_;
    std::uint64_t dropped_ = 0;
};

}  // namespace fpv
