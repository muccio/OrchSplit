#pragma once

#include <array>
#include <atomic>
#include <utility>

namespace orchsplit
{

/**
 * Lock-free Single-Producer Single-Consumer (SPSC) TripleBuffer.
 * Producer writes to its private slot and publishes atomically.
 * Consumer reads from its private slot without blocking or allocating.
 */
template <typename T>
class TripleBuffer
{
public:
    TripleBuffer() = default;

    void publish(T value)
    {
        buffers[static_cast<size_t>(writeIndex)] = std::move(value);
        const int prev = middleState.exchange(writeIndex | kDirtyBit, std::memory_order_acq_rel);
        writeIndex = prev & kIndexMask;
    }

    bool consume() noexcept
    {
        const int currentMiddle = middleState.load(std::memory_order_acquire);
        if ((currentMiddle & kDirtyBit) == 0)
            return false;

        const int prev = middleState.exchange(readIndex, std::memory_order_acq_rel);
        readIndex = prev & kIndexMask;
        return true;
    }

    const T& getReadBuffer() const noexcept
    {
        return buffers[static_cast<size_t>(readIndex)];
    }

    T& getReadBuffer() noexcept
    {
        return buffers[static_cast<size_t>(readIndex)];
    }

private:
    static constexpr int kIndexMask = 0x3;
    static constexpr int kDirtyBit = 0x4;

    std::array<T, 3> buffers {};
    int writeIndex = 0;
    int readIndex = 2;
    std::atomic<int> middleState { 1 };
};

} // namespace orchsplit
