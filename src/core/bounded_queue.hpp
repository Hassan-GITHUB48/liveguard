#pragma once

#include <condition_variable>
#include <cstddef>
#include <cstdint>
#include <mutex>
#include <optional>
#include <stdexcept>
#include <type_traits>
#include <utility>
#include <vector>

namespace liveguard {

// What push() does when the queue is full.
enum class OverflowPolicy : std::uint8_t {
    kDropOldest,  // Discard the oldest item: latency stays bounded, some items are lost.
    kBlock,       // Wait for space: nothing is lost here, but the producer falls behind.
};

// Fixed-capacity FIFO ring buffer, safe for any number of producers and consumers. `Mutex` can be
// replaced so that the benchmarks can time the lock.
template <typename T, typename Mutex = std::mutex>
class BoundedQueue {
  public:
    BoundedQueue(std::size_t capacity, OverflowPolicy policy) : slots_(capacity), policy_(policy) {
        if (capacity == 0) {
            throw std::invalid_argument("queue capacity must be at least 1");
        }
    }

    // Returns false, discarding the item, if the queue is closed.
    bool push(T item) {
        {
            std::unique_lock lock(mutex_);
            if (policy_ == OverflowPolicy::kBlock) {
                not_full_.wait(lock, [this] { return size_ < slots_.size() || closed_; });
            }
            if (closed_) {
                return false;
            }
            // When full, the slot after the newest item is also the oldest item's slot. Swapping
            // moves the evicted item into `item`, so it is freed after the lock is released.
            std::swap(slots_[(head_ + size_) % slots_.size()], item);
            if (size_ == slots_.size()) {
                head_ = (head_ + 1) % slots_.size();
                ++dropped_;
            } else {
                ++size_;
            }
        }
        not_empty_.notify_one();
        return true;
    }

    // Waits for an item. Returns nullopt once the queue is closed and empty.
    std::optional<T> pop() {
        std::optional<T> item;
        {
            std::unique_lock lock(mutex_);
            not_empty_.wait(lock, [this] { return size_ > 0 || closed_; });
            if (size_ == 0) {
                return std::nullopt;
            }
            item = std::move(slots_[head_]);
            head_ = (head_ + 1) % slots_.size();
            --size_;
        }
        not_full_.notify_one();
        return item;
    }

    // Wakes every waiting thread. Later pushes fail; items already queued can still be popped.
    void close() {
        {
            const std::scoped_lock lock(mutex_);
            closed_ = true;
        }
        not_empty_.notify_all();
        not_full_.notify_all();
    }

    [[nodiscard]] std::size_t size() const {
        const std::scoped_lock lock(mutex_);
        return size_;
    }

    // Items evicted by kDropOldest so far.
    [[nodiscard]] std::uint64_t dropped() const {
        const std::scoped_lock lock(mutex_);
        return dropped_;
    }

  private:
    // The plain condition_variable is faster, but works only with std::mutex.
    using Condition = std::conditional_t<std::is_same_v<Mutex, std::mutex>, std::condition_variable,
                                         std::condition_variable_any>;

    mutable Mutex mutex_;  // Guards everything below except policy_, which never changes.
    Condition not_empty_;
    Condition not_full_;
    std::vector<T> slots_;
    std::size_t head_ = 0;  // Index of the oldest item.
    std::size_t size_ = 0;
    std::uint64_t dropped_ = 0;
    bool closed_ = false;
    const OverflowPolicy policy_;
};

}  // namespace liveguard
