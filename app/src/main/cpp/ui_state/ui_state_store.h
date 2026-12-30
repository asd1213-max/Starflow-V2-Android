#pragma once

#include <memory>
#include <mutex>
#include <utility>

#include "ui_state.h"

namespace quota {

// 线程安全的 UiState 快照存储。业务线程写入，渲染线程每帧只读取 shared_ptr。
class UiStateStore {
public:
    void set(UiState state) {
        std::lock_guard<std::mutex> lock(mutex_);
        if (state.revision == 0) {
            state.revision = ++lastRevision_;
        } else if (state.revision > lastRevision_) {
            lastRevision_ = state.revision;
        }
        current_ = std::make_shared<UiState>(std::move(state));
    }

    std::shared_ptr<const UiState> get() const {
        std::lock_guard<std::mutex> lock(mutex_);
        return current_;
    }

    uint64_t revision() const {
        std::lock_guard<std::mutex> lock(mutex_);
        return current_->revision;
    }

private:
    mutable std::mutex mutex_;
    std::shared_ptr<const UiState> current_ = std::make_shared<UiState>();
    uint64_t lastRevision_ = 0;
};

} // namespace quota
