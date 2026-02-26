#pragma once

#include <queue>
#include <mutex>
#include <condition_variable>
#include <chrono>

// Thread-safe bounded queue using mutex + condition variables.
// Multiple producers and consumers are supported.
template <typename T>
class SafeQueue {
public:
    explicit SafeQueue(size_t capacity = 32)
        : capacity_(capacity), closed_(false) {}

    // Push item; blocks if the queue is full.
    // Returns false if the queue was closed before the item could be pushed.
    bool push(T item) {
        std::unique_lock<std::mutex> lock(mutex_);
        cv_not_full_.wait(lock, [this] {
            return queue_.size() < capacity_ || closed_;
        });
        if (closed_) return false;
        queue_.push(std::move(item));
        cv_not_empty_.notify_one();
        return true;
    }

    // Pop item; blocks up to `timeout` for an item to appear.
    // Returns false on timeout or if the queue is closed and empty.
    bool pop(T& out, std::chrono::milliseconds timeout = std::chrono::milliseconds(200)) {
        std::unique_lock<std::mutex> lock(mutex_);
        if (!cv_not_empty_.wait_for(lock, timeout, [this] {
                return !queue_.empty() || closed_;
            })) {
            return false;  // timed out
        }
        if (queue_.empty()) return false;  // closed with nothing left
        out = std::move(queue_.front());
        queue_.pop();
        cv_not_full_.notify_one();
        return true;
    }

    // Signal producers and consumers to stop waiting.
    void close() {
        std::lock_guard<std::mutex> lock(mutex_);
        closed_ = true;
        cv_not_empty_.notify_all();
        cv_not_full_.notify_all();
    }

    bool is_closed() const {
        std::lock_guard<std::mutex> lock(mutex_);
        return closed_;
    }

    size_t size() const {
        std::lock_guard<std::mutex> lock(mutex_);
        return queue_.size();
    }

private:
    std::queue<T>           queue_;
    mutable std::mutex      mutex_;
    std::condition_variable cv_not_empty_;
    std::condition_variable cv_not_full_;
    size_t                  capacity_;
    bool                    closed_;
};
