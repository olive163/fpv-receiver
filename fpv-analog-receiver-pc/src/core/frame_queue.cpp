// SPDX-License-Identifier: GPL-3.0-or-later
#include "fpv/core/frame_queue.hpp"

#include <chrono>

namespace fpv {

FrameQueue::FrameQueue(std::size_t capacity) : capacity_(capacity ? capacity : 1) {}

void FrameQueue::Push(Frame&& frame) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (capacity_ == 0) capacity_ = 1;
    while (queue_.size() >= capacity_) {
        queue_.pop_front();  // drop the OLDEST frame: latency beats completeness
        ++dropped_;
    }
    queue_.push_back(std::move(frame));
    cv_.notify_one();
}

bool FrameQueue::Pop(Frame& out, int timeoutMs) {
    std::unique_lock<std::mutex> lock(mutex_);
    if (timeoutMs > 0) {
        cv_.wait_for(lock, std::chrono::milliseconds(timeoutMs),
                     [this] { return !queue_.empty(); });
    } else {
        cv_.wait(lock, [this] { return !queue_.empty(); });
    }
    if (queue_.empty()) return false;
    out = std::move(queue_.front());
    queue_.pop_front();
    return true;
}

void FrameQueue::Clear() {
    std::lock_guard<std::mutex> lock(mutex_);
    queue_.clear();
}

std::size_t FrameQueue::Size() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return queue_.size();
}

std::size_t FrameQueue::Capacity() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return capacity_;
}

std::uint64_t FrameQueue::Dropped() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return dropped_;
}

void FrameQueue::SetCapacity(std::size_t capacity) {
    std::lock_guard<std::mutex> lock(mutex_);
    capacity_ = capacity ? capacity : 1;
    while (queue_.size() > capacity_) {
        queue_.pop_front();
        ++dropped_;
    }
}

}  // namespace fpv
