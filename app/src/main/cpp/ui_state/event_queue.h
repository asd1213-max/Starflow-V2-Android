#pragma once

#include <deque>
#include <mutex>
#include <utility>
#include <vector>

#include "ui_state.h"

namespace quota {

// 原生层事件队列：渲染线程 push，Kotlin 侧通过 JNI 轮询 drain。
class EventQueue {
public:
    static constexpr size_t kMaxEvents = 256;

    void push(UiEvent event) {
        std::lock_guard<std::mutex> lock(mutex_);
        // 防止消费端长时间不轮询导致队列无界增长
        if (queue_.size() >= kMaxEvents) queue_.pop_front();
        queue_.push_back(std::move(event));
    }

    std::vector<UiEvent> drain() {
        std::lock_guard<std::mutex> lock(mutex_);
        std::vector<UiEvent> out(queue_.begin(), queue_.end());
        queue_.clear();
        return out;
    }

    size_t size() const {
        std::lock_guard<std::mutex> lock(mutex_);
        return queue_.size();
    }

private:
    mutable std::mutex mutex_;
    std::deque<UiEvent> queue_;
};

} // namespace quota
